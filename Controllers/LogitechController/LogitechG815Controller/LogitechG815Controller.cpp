/*---------------------------------------------------------*\
| LogitechG815Controller.cpp                                |
|                                                           |
|   Driver for Logitech G815                                |
|                                                           |
|   Cheerpipe                                   20 Mar 2021 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <cstring>
#include "LogitechG815Controller.h"
#include "StringUtils.h"

LogitechG815Controller::LogitechG815Controller(hid_device* dev_handle_0x11, hid_device* dev_handle_0x12, std::string dev_name)
{
    dev_pkt_0x11    = dev_handle_0x11;
    dev_pkt_0x12    = dev_handle_0x12;
    name            = dev_name;
}

LogitechG815Controller::~LogitechG815Controller()
{

}

std::string LogitechG815Controller::GetNameString()
{
    return(name);
}

std::string LogitechG815Controller::GetSerialString()
{
    wchar_t serial_string[128];
    int ret = hid_get_serial_number_string(dev_pkt_0x11, serial_string, 128);

    if(ret != 0)
    {
        return("");
    }

    return(StringUtils::wstring_to_string(serial_string));
}

void LogitechG815Controller::Commit()
{
    SendCommit();
}

void LogitechG815Controller::SetDirect
    (
    unsigned char       frame_type,
    unsigned char *     frame_data
    )
{
    SendDirectFrame(frame_type, frame_data);
}

void LogitechG815Controller::SetMode
    (
    unsigned char       mode,
    unsigned short      speed,
    unsigned char       wave_direction,
    unsigned char       red,
    unsigned char       green,
    unsigned char       blue
    )
{
    /*-----------------------------------------------------*\
    | The keyboard only shows effects sent from the host    |
    | in host mode with software control set to 03 05, the  |
    | value G Hub uses. Without either it accepts them and  |
    | stays dark.                                           |
    \*-----------------------------------------------------*/
    SendOnboardMode(LOGITECH_G815_ONBOARD_MODE_HOST);
    SendSoftwareControl(LOGITECH_G815_SW_CONTROL_EFFECTS_1, LOGITECH_G815_SW_CONTROL_EFFECTS_2);
    SendMode(LOGITECH_G815_ZONE_MODE_KEYBOARD, mode, speed, wave_direction, red, green, blue);

    /*-----------------------------------------------------*\
    | The logo has no wave or ripple. Do what G Hub does:   |
    | cycle at the same speed during the waves, and show    |
    | the ripple color as static.                           |
    \*-----------------------------------------------------*/
    unsigned char logo_mode = mode;

    if(mode == LOGITECH_G815_MODE_WAVE
    || mode == LOGITECH_G815_MODE_WAVE_CENTER_OUT
    || mode == LOGITECH_G815_MODE_WAVE_CENTER_IN)
    {
        logo_mode = LOGITECH_G815_MODE_CYCLE;
    }
    else if(mode == LOGITECH_G815_MODE_RIPPLE)
    {
        logo_mode = LOGITECH_G815_MODE_STATIC;
    }

    SendMode(LOGITECH_G815_ZONE_MODE_LOGO, logo_mode, speed, wave_direction, red, green, blue);
}

void LogitechG815Controller::SetOnboard
    (
    unsigned char       profile
    )
{
    /*-----------------------------------------------------*\
    | Hand the lighting back to the keyboard's stored       |
    | profiles, like G Hub's onboard memory mode, and pick  |
    | profile 1-3 (the same as pressing M1-M3). The M keys  |
    | keep switching profiles on the keyboard afterwards.   |
    \*-----------------------------------------------------*/
    SendSoftwareControl(0x00, 0x00);
    SendOnboardMode(LOGITECH_G815_ONBOARD_MODE_ONBOARD);
    SendCurrentProfile(profile);
}

/*-------------------------------------------------------------------------------------------------*\
| Private packet sending functions.                                                                 |
\*-------------------------------------------------------------------------------------------------*/

void LogitechG815Controller::SendCommit()
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Commit packet                                  |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = 0x10;
    usb_buf[0x03]           = LOGITECH_G815_COMMIT_BYTE;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read_timeout(dev_pkt_0x11, usb_buf, 20, LOGITECH_READ_TIMEOUT);
}

void LogitechG815Controller::InitializeDirect()
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Undo the software control setting the effect modes    |
    | use, so Direct runs the way it always has             |
    \*-----------------------------------------------------*/
    SendSoftwareControl(0x00, 0x00);

    /*-----------------------------------------------------*\
    | Switch to host mode first. The effect commands below  |
    | carry the persistence flag, which might save "off"    |
    | into the active profile if a stored profile is in     |
    | control.                                              |
    \*-----------------------------------------------------*/
    SendOnboardMode(LOGITECH_G815_ONBOARD_MODE_HOST);

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Commit packet                                  |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = 0x08;
    usb_buf[0x03]           = 0x3E;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read(dev_pkt_0x11,  usb_buf, 20);

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Commit packet                                  |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = 0x08;
    usb_buf[0x03]           = 0x1E;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read(dev_pkt_0x11,  usb_buf, 20);

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Commit packet                                  |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = 0x0F;
    usb_buf[0x03]           = 0x1E;
    usb_buf[0x10]           = 0x01;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read(dev_pkt_0x11,  usb_buf, 20);

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Commit packet                                  |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = 0x0F;
    usb_buf[0x03]           = 0x1E;
    usb_buf[0x04]           = 0x01;
    usb_buf[0x10]           = 0x01;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read(dev_pkt_0x11,  usb_buf, 20);
}

void LogitechG815Controller::SendSingleLed
    (
    unsigned char       keyCode,
    unsigned char       r,
    unsigned char       g,
    unsigned char       b
    )
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up a 6F packet with a single color                |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = 0x10;
    usb_buf[0x03]           = LOGITECH_G815_ZONE_FRAME_TYPE_LITTLE;

    usb_buf[0x04]           = keyCode;

    usb_buf[0x05]           = r;
    usb_buf[0x06]           = g;
    usb_buf[0x07]           = b;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read(dev_pkt_0x11, usb_buf, 20);
}

void LogitechG815Controller::SendDirectFrame
    (
    unsigned char       frame_type,
    unsigned char *     frame_data
    )
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Lighting Control packet                        |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = 0x10;
    usb_buf[0x03]           = frame_type;

    /*-----------------------------------------------------*\
    | Copy in frame data                                    |
    \*-----------------------------------------------------*/
    memcpy(&usb_buf[0x04], frame_data, 16);

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read_timeout(dev_pkt_0x11, usb_buf, 20, LOGITECH_READ_TIMEOUT);
}

void LogitechG815Controller::SendOnboardMode
    (
    unsigned char       onboard_mode
    )
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Set Onboard Mode packet (feature 0x8100,       |
    | function 1)                                           |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = LOGITECH_G815_FEATURE_8100_IDX;
    usb_buf[0x03]           = LOGITECH_G815_SET_ONBOARD_MODE;
    usb_buf[0x04]           = onboard_mode;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read_timeout(dev_pkt_0x11, usb_buf, 20, LOGITECH_READ_TIMEOUT);
}

void LogitechG815Controller::SendCurrentProfile
    (
    unsigned char       profile
    )
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Set Current Profile packet (feature 0x8100,    |
    | function 3). Profiles 1-3 live in sectors 1-3.        |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = LOGITECH_G815_FEATURE_8100_IDX;
    usb_buf[0x03]           = LOGITECH_G815_SET_PROFILE;
    usb_buf[0x04]           = 0x00;
    usb_buf[0x05]           = profile;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read_timeout(dev_pkt_0x11, usb_buf, 20, LOGITECH_READ_TIMEOUT);
}

void LogitechG815Controller::SendSoftwareControl
    (
    unsigned char       control,
    unsigned char       flags
    )
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Set up Software Control packet (feature 0x8071,       |
    | function 5). Byte 4 = 1 sets the value; the meaning   |
    | of the two value bytes is not known, they are copied  |
    | from G Hub.                                           |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = LOGITECH_G815_FEATURE_8071_IDX;
    usb_buf[0x03]           = LOGITECH_G815_SET_SW_CONTROL;
    usb_buf[0x04]           = 0x01;
    usb_buf[0x05]           = control;
    usb_buf[0x06]           = flags;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read_timeout(dev_pkt_0x11, usb_buf, 20, LOGITECH_READ_TIMEOUT);
}

void LogitechG815Controller::SendMode
    (
    unsigned char       zone,
    unsigned char       mode,
    unsigned short      speed,
    unsigned char       wave_direction,
    unsigned char       red,
    unsigned char       green,
    unsigned char       blue
    )
{
    unsigned char usb_buf[20];

    /*-----------------------------------------------------*\
    | Zero out buffer                                       |
    \*-----------------------------------------------------*/
    memset(usb_buf, 0x00, sizeof(usb_buf));

    /*-----------------------------------------------------*\
    | Each zone lists its effects in its own order (0x8071  |
    | function 0). Off, static, breathing and cycle follow  |
    | the keyboard zone; the logo zone has cycle before     |
    | breathing. The three waves share one keyboard effect. |
    \*-----------------------------------------------------*/
    unsigned char effect = mode;

    if(zone == LOGITECH_G815_ZONE_MODE_LOGO)
    {
        if(mode == LOGITECH_G815_MODE_CYCLE)
        {
            effect = LOGITECH_G815_LOGO_EFFECT_CYCLE;
        }
        else if(mode == LOGITECH_G815_MODE_BREATHING)
        {
            effect = LOGITECH_G815_LOGO_EFFECT_BREATHING;
        }
    }
    else if(mode == LOGITECH_G815_MODE_WAVE
         || mode == LOGITECH_G815_MODE_WAVE_CENTER_OUT
         || mode == LOGITECH_G815_MODE_WAVE_CENTER_IN)
    {
        effect = LOGITECH_G815_KEYBOARD_EFFECT_WAVE;
    }
    else if(mode == LOGITECH_G815_MODE_RIPPLE)
    {
        effect = LOGITECH_G815_KEYBOARD_EFFECT_RIPPLE;
    }

    /*-----------------------------------------------------*\
    | Set up Set Effect packet (feature 0x8071, function 1) |
    \*-----------------------------------------------------*/
    usb_buf[0x00]           = 0x11;
    usb_buf[0x01]           = 0xFF;
    usb_buf[0x02]           = LOGITECH_G815_FEATURE_8071_IDX;
    usb_buf[0x03]           = LOGITECH_G815_SET_EFFECT;
    usb_buf[0x04]           = zone;

    usb_buf[0x05]           = effect;

    usb_buf[0x06]           = red;
    usb_buf[0x07]           = green;
    usb_buf[0x08]           = blue;

    /*-----------------------------------------------------*\
    | Cycle, breathing and wave take a period in ms         |
    \*-----------------------------------------------------*/
    unsigned short period = 100 * speed;

    if(mode == LOGITECH_G815_MODE_STATIC)
    {
        usb_buf[0x09]       = 0x02;
    }
    else if(mode == LOGITECH_G815_MODE_CYCLE)
    {
        usb_buf[0x0B]       = period >> 8;
        usb_buf[0x0C]       = period & 0xFF;
        usb_buf[0x0D]       = 0x64;
    }
    else if(mode == LOGITECH_G815_MODE_BREATHING)
    {
        usb_buf[0x09]       = period >> 8;
        usb_buf[0x0A]       = period & 0xFF;
        usb_buf[0x0C]       = 0x64;
    }
    else if(effect == LOGITECH_G815_KEYBOARD_EFFECT_WAVE)
    {
        if(mode == LOGITECH_G815_MODE_WAVE_CENTER_OUT)
        {
            wave_direction  = LOGITECH_G815_WAVE_DIRECTION_CENTER_OUT;
        }
        else if(mode == LOGITECH_G815_MODE_WAVE_CENTER_IN)
        {
            wave_direction  = LOGITECH_G815_WAVE_DIRECTION_CENTER_IN;
        }

        /*-------------------------------------------------*\
        | The wave's period is split: low byte before the   |
        | direction, high byte after the intensity          |
        \*-------------------------------------------------*/
        usb_buf[0x0C]       = period & 0xFF;
        usb_buf[0x0D]       = wave_direction;
        usb_buf[0x0E]       = 0x64;
        usb_buf[0x0F]       = period >> 8;
    }
    else if(effect == LOGITECH_G815_KEYBOARD_EFFECT_RIPPLE)
    {
        /*-------------------------------------------------*\
        | Ripple takes a duration, larger is slower         |
        \*-------------------------------------------------*/
        usb_buf[0x0B]       = (unsigned char)speed;
    }

    usb_buf[0x10]           = 0x01;

    /*-----------------------------------------------------*\
    | Send packet                                           |
    \*-----------------------------------------------------*/
    hid_write(dev_pkt_0x11, usb_buf, 20);
    hid_read_timeout(dev_pkt_0x11, usb_buf, 20, LOGITECH_READ_TIMEOUT);
}
