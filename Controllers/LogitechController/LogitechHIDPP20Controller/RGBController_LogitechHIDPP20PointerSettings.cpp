/*---------------------------------------------------------*\
| RGBController_LogitechHIDPP20PointerSettings.cpp          |
|                                                           |
|   Exposes a HID++ 2.0 device's DPI, report rate and       |
|   onboard/host mode as device-specific configuration, so  |
|   the device editor and SDK clients (packet 1130) can     |
|   change them and OpenRGB profiles save them.             |
|                                                           |
|   Keys, all optional, present only when the device has    |
|   the feature:                                            |
|     dpi          integer, sensor DPI                      |
|     report_rate  integer enum, polling rate in Hz         |
|     control      string enum, "Onboard profile" or        |
|                  "Software"; only on devices whose        |
|                  lighting we don't drive, since lighting  |
|                  control already puts the device in host  |
|                  mode                                     |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cmath>
#include "RGBController_LogitechHIDPP20.h"
#include "LogManager.h"

#include <chrono>

using json = nlohmann::json;

static const char* CONTROL_ONBOARD  = "Onboard profile";
static const char* CONTROL_SOFTWARE = "Software";

static int RateMsToHz(uint8_t ms)
{
    return (ms == 0) ? 0 : (int)std::lround(1000.0 / ms);
}

static bool OffersControl(const HIDPP20DeviceCapabilities& caps, const HIDPP20PointerSettings& pointer)
{
    return pointer.has_onboard_mode && !caps.has_zone_effects && !caps.has_perkey;
}

void RGBController_LogitechHIDPP20::InitPointerConfiguration()
{
    const HIDPP20DeviceCapabilities& caps    = controller->GetCapabilities();
    const HIDPP20PointerSettings&    pointer = controller->GetPointerSettings();

    if(!pointer.Any())
    {
        return;
    }

    json settings;

    try
    {
        settings = json::parse(configuration);
    }
    catch(...)
    {
    }

    json& schema = settings["schema"];
    int   order  = 0;

    if(OffersControl(caps, pointer))
    {
        schema["control"] =
        {
            { "title",       "Settings Source" },
            { "type",        "string" },
            { "description", "Onboard profile: the mouse runs its stored profile and works the same without OpenRGB. "
                             "Software: OpenRGB sets the polling rate too; the mouse returns to its profile when OpenRGB exits." },
            { "enum",        { CONTROL_ONBOARD, CONTROL_SOFTWARE } },
            { "default",     CONTROL_ONBOARD },
            { "order",       order++ }
        };
    }

    if(pointer.has_dpi)
    {
        const HIDPP20DpiRun& first = pointer.dpi_runs.front();
        const HIDPP20DpiRun& last  = pointer.dpi_runs.back();
        bool                 range = false;

        for(size_t i = 0; i < pointer.dpi_runs.size(); i++)
        {
            range = range || (pointer.dpi_runs[i].step != 0);
        }

        json dpi =
        {
            { "title",       "DPI" },
            { "type",        "integer" },
            { "description", "Sensor resolution. The device's own DPI buttons can still change it." },
            { "default",     pointer.dpi_default != 0 ? pointer.dpi_default : pointer.dpi_current },
            { "order",       order++ }
        };

        if(range)
        {
            dpi["minimum"]    = first.low;
            dpi["maximum"]    = last.high;
            dpi["multipleOf"] = first.step != 0 ? first.step : 1;
        }
        else
        {
            json values = json::array();

            for(size_t i = 0; i < pointer.dpi_runs.size(); i++)
            {
                values.push_back(pointer.dpi_runs[i].low);
            }

            dpi["enum"] = values;
        }

        schema["dpi"] = dpi;
    }

    if(pointer.has_report_rate)
    {
        json values = json::array();

        for(size_t i = 0; i < pointer.report_rates_ms.size(); i++)
        {
            values.push_back(RateMsToHz(pointer.report_rates_ms[i]));
        }

        schema["report_rate"] =
        {
            { "title",       "Polling Rate (Hz)" },
            { "type",        "integer" },
            { "description", OffersControl(caps, pointer)
                             ? "Takes effect in Software mode. In Onboard profile mode the profile's rate applies."
                             : "How often the device reports to the computer." },
            { "enum",        values },
            { "default",     RateMsToHz(pointer.report_rate_ms) },
            { "order",       order++ }
        };
    }

    configuration = settings.dump();
    flags        |= CONTROLLER_FLAG_MANUALLY_CONFIGURABLE_DEVICE_SPECIFIC;

    StorePointerValues(controller->PointerSnapshot());
    StartPointerPoll();
}

/*---------------------------------------------------------*\
| Write what the device reports into the configuration, so  |
| the editor and clients see the truth, including any       |
| change the device refused.                                |
\*---------------------------------------------------------*/
void RGBController_LogitechHIDPP20::StorePointerValues(const HIDPP20PointerSettings& pointer)
{
    const HIDPP20DeviceCapabilities& caps = controller->GetCapabilities();

    json settings;

    try
    {
        settings = json::parse(configuration);
    }
    catch(...)
    {
        return;
    }

    json& config = settings["configuration"];

    if(OffersControl(caps, pointer))
    {
        config["control"] = pointer.onboard_mode ? CONTROL_ONBOARD : CONTROL_SOFTWARE;
    }

    if(pointer.has_dpi)
    {
        config["dpi"] = pointer.dpi_current;
    }

    if(pointer.has_report_rate)
    {
        config["report_rate"] = RateMsToHz(pointer.report_rate_ms);
    }

    configuration = settings.dump();
}

void RGBController_LogitechHIDPP20::DeviceUpdateDeviceSpecificConfiguration()
{
    const HIDPP20DeviceCapabilities& caps    = controller->GetCapabilities();
    const HIDPP20PointerSettings&    pointer = controller->GetPointerSettings();

    if(!pointer.Any())
    {
        return;
    }

    json config;

    try
    {
        config = json::parse(configuration).at("configuration");
    }
    catch(...)
    {
        return;
    }

    /*-----------------------------------------------------*\
    | Mode first: the report rate only sticks in host mode. |
    \*-----------------------------------------------------*/
    if(OffersControl(caps, pointer) && config.contains("control") && config["control"].is_string())
    {
        bool want_onboard = (config["control"].get<std::string>() != CONTROL_SOFTWARE);

        if(want_onboard != pointer.onboard_mode)
        {
            controller->SetOnboardMode(want_onboard);
        }
    }

    if(pointer.has_report_rate && config.contains("report_rate") && config["report_rate"].is_number_integer())
    {
        int     hz      = config["report_rate"].get<int>();
        uint8_t best_ms = 0;
        int     best    = 0x7FFFFFFF;

        for(size_t i = 0; i < pointer.report_rates_ms.size(); i++)
        {
            int dist = std::abs(RateMsToHz(pointer.report_rates_ms[i]) - hz);

            if(dist < best)
            {
                best    = dist;
                best_ms = pointer.report_rates_ms[i];
            }
        }

        if(best_ms != 0 && best_ms != pointer.report_rate_ms)
        {
            controller->SetReportRateMs(best_ms);
        }
    }

    if(pointer.has_dpi && config.contains("dpi") && config["dpi"].is_number_integer())
    {
        int dpi = config["dpi"].get<int>();

        if(dpi > 0 && dpi <= 0xFFFF && controller->SnapDpi((uint16_t)dpi) != pointer.dpi_current)
        {
            controller->SetSensorDpi((uint16_t)dpi);
        }
    }

    StorePointerValues(controller->PointerSnapshot());
}

/*---------------------------------------------------------*\
| Pointer settings poll                                     |
|                                                           |
| Rereads DPI, report rate and mode every 2 s, or every 5 s |
| on a device with lighting, to leave its frames room.      |
| The HID++ reads happen without AccessMutex, so clients    |
| aren't held up; only a change takes it, to rewrite the    |
| configuration, and then signals clients, which get the    |
| new device description. Skipped while the device is       |
| offline or asleep, so a wireless device isn't kept awake. |
\*---------------------------------------------------------*/
static const std::chrono::milliseconds POINTER_POLL_INTERVAL(2000);
static const std::chrono::milliseconds POINTER_POLL_INTERVAL_LIGHTING(5000);

static bool PointerValuesDiffer(const HIDPP20PointerSettings& a, const HIDPP20PointerSettings& b)
{
    return (a.dpi_current    != b.dpi_current)
        || (a.report_rate_ms != b.report_rate_ms)
        || (a.onboard_mode   != b.onboard_mode);
}

void RGBController_LogitechHIDPP20::StartPointerPoll()
{
    if(pointer_poll_thread != nullptr)
    {
        return;
    }

    pointer_poll_running = true;
    pointer_poll_thread  = new std::thread(&RGBController_LogitechHIDPP20::PointerPollThread, this);
}

void RGBController_LogitechHIDPP20::StopPointerPoll()
{
    if(pointer_poll_thread == nullptr)
    {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(pointer_poll_mutex);
        pointer_poll_running = false;
    }
    pointer_poll_cv.notify_all();

    pointer_poll_thread->join();
    delete pointer_poll_thread;
    pointer_poll_thread = nullptr;
}

void RGBController_LogitechHIDPP20::PointerPollThread()
{
    HIDPP20PointerSettings    last     = controller->PointerSnapshot();
    std::chrono::milliseconds interval = settings_only ? POINTER_POLL_INTERVAL : POINTER_POLL_INTERVAL_LIGHTING;

    while(true)
    {
        {
            std::unique_lock<std::mutex> lock(pointer_poll_mutex);

            pointer_poll_cv.wait_for(lock, interval, [this] { return !pointer_poll_running.load(); });

            if(!pointer_poll_running)
            {
                return;
            }
        }

        if(!controller->IsOnline()
        || controller->GetPowerState() == HIDPP20_POWER_SLEEPING
        || controller->DiscoveryInProgress())
        {
            continue;
        }

        controller->RefreshPointerSettings();

        HIDPP20PointerSettings now = controller->PointerSnapshot();

        if(!PointerValuesDiffer(now, last))
        {
            continue;
        }

        LOG_DEBUG("[%s] Pointer settings changed on the device: dpi %u -> %u, rate %u -> %u ms, onboard %d -> %d",
                  name.c_str(), last.dpi_current, now.dpi_current, last.report_rate_ms, now.report_rate_ms,
                  (int)last.onboard_mode, (int)now.onboard_mode);

        last = now;

        AccessMutex.lock();
        StorePointerValues(now);
        AccessMutex.unlock();

        SignalUpdate(RGBCONTROLLER_UPDATE_REASON_SETDEVICESPECIFICCONFIGURATION);
    }
}
