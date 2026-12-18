/*---------------------------------------------------------*\
| LogitechHIDPP20PointerSettings.cpp                        |
|                                                           |
|   Non-lighting settings for Logitech HID++ 2.0 devices:   |
|   sensor DPI (0x2201 Adjustable DPI), report rate         |
|   (0x8060) and onboard/host mode (0x8100).                |
|                                                           |
|   Everything is keyed on the features the device lists,   |
|   so any mouse or keyboard with these features gets them, |
|   wired, behind a receiver or over Bluetooth. Observed on |
|   the MX518 (046D:C08E, firmware U1 40.00):               |
|     - setSensorDpi works in onboard and host mode, and    |
|       takes any value, even one off the step grid.        |
|     - setReportRate answers InvalidArgument in onboard    |
|       mode; it only works in host mode.                   |
|     - Back in onboard mode the profile's report rate      |
|       returns but the DPI set in host mode stays.         |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "LogitechHIDPP20Controller.h"
#include "LogManager.h"

#define LOG_TAG log_tag.c_str()

/*---------------------------------------------------------*\
| 0x2201 list values: 0 ends the list, 0xE001..0xFFFF is a  |
| hyphen whose low 13 bits are the step between the values  |
| either side of it.                                        |
\*---------------------------------------------------------*/
static const uint16_t DPI_HYPHEN_FLAG = 0xE000;

bool LogitechHIDPP20Controller::DiscoverPointerSettings()
{
    std::lock_guard<std::recursive_mutex> lock(transaction_mutex);

    pointer = HIDPP20PointerSettings();

    /*-----------------------------------------------------*\
    | 0x2201: sensor 0 only. Multi-sensor devices are not   |
    | known to us; the first sensor is the one that moves   |
    | the pointer on every device libratbag lists.          |
    \*-----------------------------------------------------*/
    uint8_t idx_dpi = GetFeatureIndex(HIDPP20_FEAT_ADJUSTABLE_DPI);

    if(idx_dpi != 0)
    {
        uint8_t send[1] = { 0x00 };
        uint8_t recv[16] = {};

        if(SendAcked(idx_dpi, FN_2201_GET_SENSOR_DPI_LIST, send, 1, recv, sizeof(recv)) > 0)
        {
            std::vector<uint16_t> values;

            for(size_t i = 1; i + 1 < sizeof(recv); i += 2)
            {
                uint16_t v = (uint16_t)((recv[i] << 8) | recv[i + 1]);

                if(v == 0)
                {
                    break;
                }

                values.push_back(v);
            }

            for(size_t i = 0; i < values.size(); i++)
            {
                if(values[i] >= DPI_HYPHEN_FLAG)
                {
                    continue;
                }

                if(i + 2 < values.size() && values[i + 1] > DPI_HYPHEN_FLAG && values[i + 2] < DPI_HYPHEN_FLAG)
                {
                    HIDPP20DpiRun run = { values[i], values[i + 2], (uint16_t)(values[i + 1] - DPI_HYPHEN_FLAG) };
                    pointer.dpi_runs.push_back(run);
                    i += 2;
                }
                else
                {
                    HIDPP20DpiRun run = { values[i], values[i], 0 };
                    pointer.dpi_runs.push_back(run);
                }
            }
        }

        if(!pointer.dpi_runs.empty()
        && SendAcked(idx_dpi, FN_2201_GET_SENSOR_DPI, send, 1, recv, sizeof(recv)) > 0)
        {
            pointer.dpi_current = (uint16_t)((recv[1] << 8) | recv[2]);
            pointer.dpi_default = (uint16_t)((recv[3] << 8) | recv[4]);    /* 0 on feature version 0 */
            pointer.has_dpi     = (pointer.dpi_current != 0);
        }
    }

    /*-----------------------------------------------------*\
    | 0x8060: bit n of the list means an interval of n+1 ms |
    \*-----------------------------------------------------*/
    uint8_t idx_rate = GetFeatureIndex(HIDPP20_FEAT_REPORT_RATE);

    if(idx_rate != 0)
    {
        uint8_t recv[16] = {};

        if(SendAcked(idx_rate, FN_8060_GET_REPORT_RATE_LIST, nullptr, 0, recv, sizeof(recv)) > 0)
        {
            for(uint8_t bit = 0; bit < 8; bit++)
            {
                if(recv[0] & (1 << bit))
                {
                    pointer.report_rates_ms.push_back(bit + 1);
                }
            }
        }

        if(!pointer.report_rates_ms.empty()
        && SendAcked(idx_rate, FN_8060_GET_REPORT_RATE, nullptr, 0, recv, sizeof(recv)) > 0)
        {
            pointer.report_rate_ms  = recv[0];
            pointer.has_report_rate = (pointer.report_rate_ms != 0);
        }
    }

    /*-----------------------------------------------------*\
    | 0x8100 mode: 1 = onboard, 2 = host                    |
    \*-----------------------------------------------------*/
    if(caps.idx_onboard_profiles != 0)
    {
        uint8_t recv[16] = {};

        if(SendAcked(caps.idx_onboard_profiles, FN_8100_GET_ONBOARD_MODE, nullptr, 0, recv, sizeof(recv)) > 0)
        {
            pointer.has_onboard_mode = (recv[0] == 0x01 || recv[0] == 0x02);
            pointer.onboard_mode     = (recv[0] != 0x02);
        }
    }

    if(pointer.Any())
    {
        LOG_INFO("%s Pointer settings: dpi=%u (default %u, %u run(s)), report rate=%u ms (%u choices), mode=%s",
                 LOG_TAG, pointer.dpi_current, pointer.dpi_default, (unsigned)pointer.dpi_runs.size(),
                 pointer.report_rate_ms, (unsigned)pointer.report_rates_ms.size(),
                 pointer.has_onboard_mode ? (pointer.onboard_mode ? "onboard" : "host") : "n/a");
    }

    return pointer.Any();
}

/*---------------------------------------------------------*\
| Nearest DPI the device lists. The firmware accepts values |
| off its own grid, so we keep to the grid ourselves.       |
\*---------------------------------------------------------*/
uint16_t LogitechHIDPP20Controller::SnapDpi(uint16_t dpi) const
{
    uint16_t best      = dpi;
    unsigned best_dist = 0xFFFFFFFF;

    for(size_t i = 0; i < pointer.dpi_runs.size(); i++)
    {
        const HIDPP20DpiRun& run = pointer.dpi_runs[i];
        uint16_t candidate;

        if(dpi <= run.low || run.step == 0)
        {
            candidate = run.low;
        }
        else if(dpi >= run.high)
        {
            candidate = run.high;
        }
        else
        {
            unsigned steps = ((unsigned)(dpi - run.low) + run.step / 2) / run.step;
            candidate      = (uint16_t)(run.low + steps * run.step);

            if(candidate > run.high)
            {
                candidate = run.high;
            }
        }

        unsigned dist = (candidate > dpi) ? (unsigned)(candidate - dpi) : (unsigned)(dpi - candidate);

        if(dist < best_dist)
        {
            best      = candidate;
            best_dist = dist;
        }
    }

    return best;
}

bool LogitechHIDPP20Controller::SetSensorDpi(uint16_t dpi)
{
    std::lock_guard<std::recursive_mutex> lock(transaction_mutex);

    uint8_t idx_dpi = GetFeatureIndex(HIDPP20_FEAT_ADJUSTABLE_DPI);

    if(idx_dpi == 0 || !pointer.has_dpi)
    {
        return false;
    }

    dpi = SnapDpi(dpi);

    uint8_t send[3] = { 0x00, (uint8_t)(dpi >> 8), (uint8_t)(dpi & 0xFF) };
    uint8_t recv[16] = {};

    if(SendAcked(idx_dpi, FN_2201_SET_SENSOR_DPI, send, sizeof(send), recv, sizeof(recv)) <= 0)
    {
        LOG_WARNING("%s setSensorDpi(%u) failed", LOG_TAG, dpi);
        RefreshPointerSettings();
        return false;
    }

    RefreshPointerSettings();
    return true;
}

bool LogitechHIDPP20Controller::SetReportRateMs(uint8_t interval_ms)
{
    std::lock_guard<std::recursive_mutex> lock(transaction_mutex);

    uint8_t idx_rate = GetFeatureIndex(HIDPP20_FEAT_REPORT_RATE);

    if(idx_rate == 0 || !pointer.has_report_rate)
    {
        return false;
    }

    uint8_t send[1]  = { interval_ms };
    uint8_t recv[16] = {};
    uint8_t err      = 0;

    if(SendAcked(idx_rate, FN_8060_SET_REPORT_RATE, send, sizeof(send), recv, sizeof(recv),
                 HIDPP20_POLICY_RELIABLE, &err) <= 0)
    {
        /*-------------------------------------------------*\
        | InvalidArgument (2) is what onboard mode answers: |
        | the active profile owns the report rate there.    |
        \*-------------------------------------------------*/
        LOG_WARNING("%s setReportRate(%u ms) failed (HID++ error %u%s)", LOG_TAG, interval_ms, err,
                    (err == 2 && pointer.onboard_mode) ? ", onboard mode owns it" : "");
        RefreshPointerSettings();
        return false;
    }

    RefreshPointerSettings();
    return true;
}

bool LogitechHIDPP20Controller::SetOnboardMode(bool onboard)
{
    std::lock_guard<std::recursive_mutex> lock(transaction_mutex);

    if(caps.idx_onboard_profiles == 0 || !pointer.has_onboard_mode)
    {
        return false;
    }

    /*-----------------------------------------------------*\
    | Leaving onboard mode arms Shutdown, so the device     |
    | goes back to its profile when OpenRGB lets it go.     |
    \*-----------------------------------------------------*/
    if(!onboard && !initialized)
    {
        Initialize();
    }

    uint8_t         send[1] = { (uint8_t)(onboard ? 0x01 : 0x02) };
    blankFAPmessage response;

    bool ok = SendAckedIntoFAP(caps.idx_onboard_profiles, FN_8100_SET_ONBOARD_MODE, send, 1, response) > 0;

    LOG_DEBUG("%s OnboardProfiles set to %s mode%s", LOG_TAG, onboard ? "onboard" : "host", ok ? "" : " FAILED");

    RefreshPointerSettings();
    return ok;
}

/*---------------------------------------------------------*\
| Re-read the live values, keeping the discovered ranges.   |
\*---------------------------------------------------------*/
HIDPP20PointerSettings LogitechHIDPP20Controller::PointerSnapshot()
{
    std::lock_guard<std::recursive_mutex> lock(transaction_mutex);

    return pointer;
}

void LogitechHIDPP20Controller::RefreshPointerSettings()
{
    std::lock_guard<std::recursive_mutex> lock(transaction_mutex);

    uint8_t recv[16] = {};

    uint8_t idx_dpi = GetFeatureIndex(HIDPP20_FEAT_ADJUSTABLE_DPI);

    if(pointer.has_dpi && idx_dpi != 0)
    {
        uint8_t send[1] = { 0x00 };

        if(SendAcked(idx_dpi, FN_2201_GET_SENSOR_DPI, send, 1, recv, sizeof(recv)) > 0)
        {
            pointer.dpi_current = (uint16_t)((recv[1] << 8) | recv[2]);
        }
    }

    uint8_t idx_rate = GetFeatureIndex(HIDPP20_FEAT_REPORT_RATE);

    if(pointer.has_report_rate && idx_rate != 0)
    {
        if(SendAcked(idx_rate, FN_8060_GET_REPORT_RATE, nullptr, 0, recv, sizeof(recv)) > 0)
        {
            pointer.report_rate_ms = recv[0];
        }
    }

    if(pointer.has_onboard_mode && caps.idx_onboard_profiles != 0)
    {
        if(SendAcked(caps.idx_onboard_profiles, FN_8100_GET_ONBOARD_MODE, nullptr, 0, recv, sizeof(recv)) > 0)
        {
            pointer.onboard_mode = (recv[0] != 0x02);
        }
    }
}
