/*---------------------------------------------------------*\
| RGBController_CorsairICueLink.cpp                         |
|                                                           |
|   Driver for Corsair iCue Link Devices                    |
|                                                           |
|   Aiden Vigue (acvigue)                       02 Mar 2025 |
|   Adam Honse <calcprogrammer1@gmail.com>      01 Aug 2025 |
|   Nikola Jurkovic (jurkovic.nikola)           11 Aug 2025 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cmath>
#include <map>
#include "CorsairICueLinkProtocol.h"
#include "RGBController_CorsairICueLink.h"

using namespace std::chrono_literals;

/**------------------------------------------------------------------*\
    @name Corsair iCUE Link Device Controller
    @category Cooler
    @type USB
    @save :x:
    @direct :white_check_mark:
    @effects :x:
    @detectors DetectCorsairICueLinkController
    @comment
\*-------------------------------------------------------------------*/

RGBController_CorsairICueLink::RGBController_CorsairICueLink(CorsairICueLinkController* controller)
{
    this->controller        = controller;

    name                    = controller->GetNameString();
    vendor                  = "Corsair";
    description             = "iCUE Link Device";
    version                 = controller->GetFirmwareString();
    location                = controller->GetLocationString();
    serial                  = controller->GetSerialString();
    type                    = DEVICE_TYPE_COOLER;

    mode Direct;
    Direct.name             = "Direct";
    Direct.value            = 0;
    Direct.flags            = MODE_FLAG_HAS_PER_LED_COLOR;
    Direct.color_mode       = MODE_COLORS_PER_LED;
    modes.push_back(Direct);

    /*-----------------------------------------------------*\
    | Onboard hands the lighting back to the hub's stored   |
    | lighting, as when OpenRGB lets go of it               |
    \*-----------------------------------------------------*/
    mode Onboard;
    Onboard.name            = "Onboard";
    Onboard.value           = 1;
    Onboard.flags           = 0;
    Onboard.color_mode      = MODE_COLORS_NONE;
    modes.push_back(Onboard);

    onboard                 = false;

    SetupZones();

    keepalive_thread_run    = 1;
    keepalive_thread        = new std::thread(&RGBController_CorsairICueLink::KeepaliveThread, this);
}

RGBController_CorsairICueLink::~RGBController_CorsairICueLink()
{
    Shutdown();

    keepalive_thread_run = 0;
    keepalive_thread->join();
    delete keepalive_thread;

    delete controller;
}

/*---------------------------------------------------------*\
| A zone for one endpoint: a matrix of its LED rings when   |
| its layout is known (one ring segment each, faces side by |
| side), otherwise a line                                   |
\*---------------------------------------------------------*/
static zone MakeEndpointZone(const CorsairICueLinkDevice* device, const std::string& name)
{
    zone new_zone;
    new_zone.name       = name;
    new_zone.type       = ZONE_TYPE_LINEAR;
    new_zone.leds_min   = device->led_channels;
    new_zone.leds_max   = new_zone.leds_min;
    new_zone.leds_count = new_zone.leds_min;

    const CorsairICueLinkLayout* layout = device->layout;

    if(layout == nullptr)
    {
        return(new_zone);
    }

    unsigned int layout_leds = 0;

    for(std::size_t ring_idx = 0; ring_idx < layout->ring_count; ring_idx++)
    {
        layout_leds += layout->rings[ring_idx].leds;
    }

    if(layout_leds != new_zone.leds_count)
    {
        return(new_zone);
    }

    /*-----------------------------------------------------*\
    | Faces sit side by side, one empty column apart        |
    \*-----------------------------------------------------*/
    unsigned int grid   = layout->grid;
    unsigned int width  = (grid * layout->faces) + (layout->faces - 1);
    unsigned int height = grid;

    new_zone.type = ZONE_TYPE_MATRIX;
    new_zone.matrix_map.Set(height, width, NULL);

    for(std::size_t i = 0; i < new_zone.matrix_map.map.size(); i++)
    {
        new_zone.matrix_map.map[i] = 0xFFFFFFFF;
    }

    const float  pi        = 3.14159265f;
    unsigned int led_idx   = 0;
    float        center    = (float)(grid / 2);

    for(std::size_t ring_idx = 0; ring_idx < layout->ring_count; ring_idx++)
    {
        const CorsairICueLinkRing& ring = layout->rings[ring_idx];

        segment new_segment;
        new_segment.name        = ring.name;
        new_segment.type        = ZONE_TYPE_LINEAR_LOOP;
        new_segment.start_idx   = led_idx;
        new_segment.leds_count  = ring.leds;
        new_zone.segments.push_back(new_segment);

        unsigned int face_x = ring.face * (grid + 1);

        for(unsigned int ring_led = 0; ring_led < ring.leds; ring_led++)
        {
            float angle = (ring.start_clock * 30.0f + (360.0f * ring_led) / ring.leds) * pi / 180.0f;
            int   x     = (int)std::lround(center + ring.radius * std::sin(angle));
            int   y     = (int)std::lround(center - ring.radius * std::cos(angle));

            new_zone.matrix_map.map[(y * width) + face_x + x] = led_idx;
            led_idx++;
        }
    }

    return(new_zone);
}

void RGBController_CorsairICueLink::SetupZones()
{
    /*-----------------------------------------------------*\
    | Number zones of a model that appears more than once,  |
    | in chain order, so each can be told apart             |
    \*-----------------------------------------------------*/
    std::map<std::string, unsigned int> model_count;
    std::map<std::string, unsigned int> model_seen;

    for(std::size_t zone_idx = 0; zone_idx < controller->GetEndpoints().size(); zone_idx++)
    {
        model_count[controller->GetEndpoints()[zone_idx]->display_name]++;
    }

    for(std::size_t zone_idx = 0; zone_idx < controller->GetEndpoints().size(); zone_idx++)
    {
        if(controller->GetEndpoints()[zone_idx]->type == 0x06)
        {
            /*-----------------------------------------------------*\
            | We skip LCD processing here                           |
            \*-----------------------------------------------------*/
            continue;
        }

        std::string zone_name = controller->GetEndpoints()[zone_idx]->display_name;

        if(model_count[zone_name] > 1)
        {
            zone_name += " " + std::to_string(++model_seen[zone_name]);
        }

        zone new_zone = MakeEndpointZone(controller->GetEndpoints()[zone_idx], zone_name);
        zones.push_back(new_zone);

        if(controller->GetEndpoints()[zone_idx]->type == 0x07 || controller->GetEndpoints()[zone_idx]->type == 0x11)
        {
            /*---------------------------------------------------------*\
            | iCUE LINK AIO 'H' Series || iCUE LINK AIO 'TITAN' Series  |
            \*---------------------------------------------------------*/
            for(std::size_t lcd_idx = 0; lcd_idx < controller->GetEndpoints().size(); lcd_idx++)
            {
                if(controller->GetEndpoints()[lcd_idx]->type == 0x06)
                {
                    zone lcd_zone = MakeEndpointZone(controller->GetEndpoints()[lcd_idx], controller->GetEndpoints()[lcd_idx]->display_name);

                    zones.push_back(lcd_zone);

                    for(unsigned int led_idx = 0; led_idx < lcd_zone.leds_count; led_idx++)
                    {
                        led new_led;
                        new_led.name = "LED " + std::to_string(led_idx + 1);

                        leds.push_back(new_led);
                    }
                }
            }
        }

        for(unsigned int led_idx = 0; led_idx < new_zone.leds_count; led_idx++)
        {
            led new_led;
            new_led.name = "LED " + std::to_string(led_idx + 1);

            leds.push_back(new_led);
        }
    }

    SetupColors();
}

void RGBController_CorsairICueLink::DeviceUpdateLEDs()
{
    if(onboard.load())
    {
        return;
    }

    controller->UpdateLights(&colors[0], colors.size());
}

void RGBController_CorsairICueLink::DeviceUpdateZoneLEDs(int /*zone*/)
{
    DeviceUpdateLEDs();
}

void RGBController_CorsairICueLink::DeviceUpdateSingleLED(int /*led*/)
{
    DeviceUpdateLEDs();
}

void RGBController_CorsairICueLink::DeviceUpdateMode()
{
    bool want_onboard = (modes[active_mode].value == 1);

    if(want_onboard != onboard.load())
    {
        /*-------------------------------------------------*\
        | Stop writing LEDs before handing the lights back, |
        | and only start again once they are ours           |
        \*-------------------------------------------------*/
        if(want_onboard)
        {
            onboard = true;
            controller->SetSoftwareControl(false);
        }
        else
        {
            controller->SetSoftwareControl(true);
            onboard = false;
        }
    }

    DeviceUpdateLEDs();
}

void RGBController_CorsairICueLink::KeepaliveThread()
{
    while(keepalive_thread_run.load())
    {
        if((std::chrono::steady_clock::now() - last_commit_time) > std::chrono::seconds(5))
        {
            DeviceUpdateLEDs();
        }
        std::this_thread::sleep_for(1s);
    }
}
