/*---------------------------------------------------------*\
| LogitechG815Controller.h                                  |
|                                                           |
|   Driver for Logitech G815                                |
|                                                           |
|   Cheerpipe                                   20 Mar 2021 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <string>
#include <hidapi.h>
#include "RGBController.h"

#define LOGITECH_G815_COMMIT_BYTE       0x7F
#define LOGITECH_READ_TIMEOUT           300     //Timeout in ms
#define LOGITECH_G815_FEATURE_8071_IDX  0x0F    //Index of RGB effects feature 0x8071
#define LOGITECH_G815_SET_EFFECT        0x1E    //0x8071 function 1, set zone effect
#define LOGITECH_G815_SET_SW_CONTROL    0x5E    //0x8071 function 5, software control
#define LOGITECH_G815_SW_CONTROL_EFFECTS_1 0x03 //Software control value G Hub uses for effects
#define LOGITECH_G815_SW_CONTROL_EFFECTS_2 0x05
#define LOGITECH_G815_FEATURE_8100_IDX  0x11    //Index of onboard profiles feature 0x8100
#define LOGITECH_G815_SET_ONBOARD_MODE  0x1E    //0x8100 function 1, set onboard mode
#define LOGITECH_G815_SET_PROFILE       0x3E    //0x8100 function 3, set current profile

enum
{
    LOGITECH_G815_ZONE_MODE_LOGO            = 0x00,
    LOGITECH_G815_ZONE_MODE_KEYBOARD        = 0x01,
    LOGITECH_G815_ZONE_MODE_MULTIMEDIA      = 0X02,
    LOGITECH_G815_ZONE_MODE_GKEYS           = 0x03,
    LOGITECH_G815_ZONE_MODE_MODIFIERS       = 0x04
};

enum
{
    LOGITECH_G815_ZONE_FRAME_TYPE_LITTLE    = 0x1F,
    LOGITECH_G815_ZONE_FRAME_TYPE_BIG       = 0x6F
};

enum
{
    LOGITECH_G815_ZONE_DIRECT_KEYBOARD      = 0x01,
    LOGITECH_G815_ZONE_DIRECT_MEDIA         = 0x02,
    LOGITECH_G815_ZONE_DIRECT_LOGO          = 0x10,
    LOGITECH_G815_ZONE_DIRECT_INDICATORS    = 0x40,
};

enum
{
    LOGITECH_G815_MODE_OFF                  = 0x00,
    LOGITECH_G815_MODE_STATIC               = 0x01,
    LOGITECH_G815_MODE_BREATHING            = 0x02,
    LOGITECH_G815_MODE_CYCLE                = 0x03,
    LOGITECH_G815_MODE_WAVE                 = 0x04,
    LOGITECH_G815_MODE_DIRECT               = 0x05,
    LOGITECH_G815_MODE_WAVE_CENTER_OUT      = 0x06,
    LOGITECH_G815_MODE_WAVE_CENTER_IN       = 0x07,
    LOGITECH_G815_MODE_RIPPLE               = 0x08,
    LOGITECH_G815_MODE_ONBOARD_M1           = 0x09,
    LOGITECH_G815_MODE_ONBOARD_M2           = 0x0A,
    LOGITECH_G815_MODE_ONBOARD_M3           = 0x0B,
};

enum
{
    LOGITECH_G815_LOGO_EFFECT_CYCLE         = 0x02,
    LOGITECH_G815_LOGO_EFFECT_BREATHING     = 0x03
};

enum
{
    LOGITECH_G815_KEYBOARD_EFFECT_WAVE      = 0x04,
    LOGITECH_G815_KEYBOARD_EFFECT_RIPPLE    = 0x05
};

/*---------------------------------------------------------------------------------------------*\
| Wave directions, named as in G Hub. 04 and 05 look the same as vertical.                      |
\*---------------------------------------------------------------------------------------------*/
enum
{
    LOGITECH_G815_WAVE_DIRECTION_LEFT_TO_RIGHT  = 0x01,    /* G Hub "Horizontal"                 */
    LOGITECH_G815_WAVE_DIRECTION_TOP_TO_BOTTOM  = 0x02,    /* G Hub "Vertical"                   */
    LOGITECH_G815_WAVE_DIRECTION_CENTER_OUT     = 0x03,
    LOGITECH_G815_WAVE_DIRECTION_RIGHT_TO_LEFT  = 0x06,    /* G Hub "Reverse Horizontal"         */
    LOGITECH_G815_WAVE_DIRECTION_BOTTOM_TO_TOP  = 0x07,    /* G Hub "Reverse Vertical"           */
    LOGITECH_G815_WAVE_DIRECTION_CENTER_IN      = 0x08
};

/*---------------------------------------------------------------------------------------------*\
| Ripple duration: 0x05 is about 0.5 s, 0x80 about 2.5 s.                                       |
\*---------------------------------------------------------------------------------------------*/
enum
{
    LOGITECH_G815_RIPPLE_SLOWEST            = 0x80,
    LOGITECH_G815_RIPPLE_NORMAL             = 0x14,
    LOGITECH_G815_RIPPLE_FASTEST            = 0x05
};

enum
{
    LOGITECH_G815_ONBOARD_MODE_ONBOARD      = 0x01,
    LOGITECH_G815_ONBOARD_MODE_HOST         = 0x02
};

/*---------------------------------------------------------------------------------------------*\
| Speed is 1000 for fast and 20000 for slow.                                                    |
| Values are multiplied by 100 later to give lots of GUI steps.                                 |
\*---------------------------------------------------------------------------------------------*/
enum
{
    LOGITECH_G815_SPEED_SLOWEST             = 0xC8,     /* Slowest speed                       */
    LOGITECH_G815_SPEED_NORMAL              = 0x32,     /* Normal speed                        */
    LOGITECH_G815_SPEED_FASTEST             = 0x0A,     /* Fastest speed                       */
};

class LogitechG815Controller
{
public:
    LogitechG815Controller(hid_device* dev_handle_0x11, hid_device* dev_handle_0x12, std::string dev_name);
    ~LogitechG815Controller();

    std::string GetNameString();
    std::string GetSerialString();

    void        Commit();
    void        InitializeDirect();
    void        SetDirect
                    (
                    unsigned char       frame_type,
                    unsigned char *     frame_data
                    );
    void        SendSingleLed
                    (
                     unsigned char       keyCode,
                     unsigned char       r,
                     unsigned char       g,
                     unsigned char       b
                    );
    void        SetMode
                    (
                    unsigned char       mode,
                    unsigned short      speed,
                    unsigned char       wave_direction,
                    unsigned char       red,
                    unsigned char       green,
                    unsigned char       blue
                    );
    void        SetOnboard
                    (
                    unsigned char       profile
                    );

private:
    hid_device* dev_pkt_0x11;
    hid_device* dev_pkt_0x12;
    std::string name;

    void        SendDirectFrame
                    (
                    unsigned char       frame_type,
                    unsigned char *     frame_data
                    );

    void        SendMode
                    (
                    unsigned char       zone,
                    unsigned char       mode,
                    unsigned short      speed,
                    unsigned char       wave_direction,
                    unsigned char       red,
                    unsigned char       green,
                    unsigned char       blue
                    );
    void        SendCommit();
    void        SendOnboardMode
                    (
                    unsigned char       onboard_mode
                    );
    void        SendSoftwareControl
                    (
                    unsigned char       control,
                    unsigned char       flags
                    );
    void        SendCurrentProfile
                    (
                    unsigned char       profile
                    );
};
