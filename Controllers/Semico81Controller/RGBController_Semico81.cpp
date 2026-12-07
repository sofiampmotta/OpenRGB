/*---------------------------------------------------------*\
| RGBController_Semico81.cpp                                |
|                                                           |
|   RGBController implementation for Semico 81-key RGB      |
|   keyboards (such as the FreeWolf F75)                    |
|                                                           |
|   Sofia M / OpenRGB Reverse Engineering       07 Dec 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "RGBController_Semico81.h"
#include "LogManager.h"

/**------------------------------------------------------------------*\
    @name Semico 81 Key Keyboard
    @category Keyboard
    @type USB
    @save :white_check_mark:
    @direct :white_check_mark:
    @effects :white_check_mark:
    @detectors DetectSemico81Controllers
    @comment
\*-------------------------------------------------------------------*/

struct PresetDef
{
    const char* name;
    uint8_t     mode_id;
    bool        has_speed;
    bool        has_color;
};

static const PresetDef PRESETS[20] = {
    { "Left and right ripples",   0x00, true,  true  },
    { "Starry dots",              0x01, true,  false },
    { "Up and Down RIpples",      0x02, true,  true  },
    { "Bidirectional ejection",   0x03, true,  true  },
    { "Spectral cycle",           0x04, true,  false },
    { "Kaleidoscope",             0x05, true,  true  },
    { "Static constant light",    0x06, false, true  },
    { "Overall breathing",        0x07, true,  true  },
    { "Cross operation",          0x08, true,  true  },
    { "Xiaguang Flying Over",     0x09, true,  false },
    { "Single key breathing",     0x0A, true,  true  },
    { "Jiangshan Picture Scroll", 0x0B, true,  true  },
    { "Snake shaped winding",     0x0C, true,  true  },
    { "Tornado storm",            0x0D, true,  true  },
    { "Top three, bottom three",  0x0E, true,  true  },
    { "Rain Falling Pavilion",    0x0F, true,  true  },
    { "Windmill",                 0x10, true,  true  },
    { "Sine Wave",                0x11, true,  true  },
    { "Galloping Horse",          0x12, true,  true  },
    { "Crisscrossing",            0x13, true,  true  }
};

RGBController_Semico81::RGBController_Semico81(Semico81Controller* controller_ptr)
{
    controller          = controller_ptr;

    name                = "Semico 81 Key Keyboard";
    vendor              = "Semico";
    type                = DEVICE_TYPE_KEYBOARD;
    description         = controller->GetDeviceName();
    location            = controller->GetLocation();

    // Mode 0: Direct Mode (Software streaming per-key RGB)
    mode Direct;
    Direct.name             = "Direct";
    Direct.value            = 0xFF;
    Direct.flags            = MODE_FLAG_HAS_PER_LED_COLOR | MODE_FLAG_MANUAL_SAVE;
    Direct.color_mode       = MODE_COLORS_PER_LED;
    modes.push_back(Direct);

    // Modes 1..20: Hardware Presets
    for(const auto& preset : PRESETS)
    {
        mode new_mode;
        new_mode.name       = preset.name;
        new_mode.value      = preset.mode_id;
        new_mode.flags      = MODE_FLAG_HAS_BRIGHTNESS
                            | MODE_FLAG_REQUIRES_ENTIRE_DEVICE;

        new_mode.brightness_min = 1;
        new_mode.brightness_max = 5;
        new_mode.brightness     = 5;

        if(preset.has_speed)
        {
            new_mode.flags |= MODE_FLAG_HAS_SPEED;
            new_mode.speed_min = 1;
            new_mode.speed_max = 5;
            new_mode.speed     = 3;
        }

        if(preset.has_color)
        {
            new_mode.flags |= MODE_FLAG_HAS_MODE_SPECIFIC_COLOR | MODE_FLAG_HAS_RANDOM_COLOR;
            new_mode.color_mode = MODE_COLORS_MODE_SPECIFIC;
            new_mode.colors_min = 1;
            new_mode.colors_max = 1;
            new_mode.colors.resize(1);
            new_mode.colors[0]  = ToRGBColor(255, 0, 0); // Default Red swatch
        }
        else
        {
            new_mode.flags |= MODE_FLAG_HAS_RANDOM_COLOR;
            new_mode.color_mode = MODE_COLORS_NONE;
        }

        modes.push_back(new_mode);
    }

    SetupZones();
    active_mode = 0; // Default to Direct Mode
}

RGBController_Semico81::~RGBController_Semico81()
{
    Shutdown();
    delete controller;
}

void RGBController_Semico81::SetupZones()
{
    zone kb_zone;
    kb_zone.name          = "Keyboard Zone";
    kb_zone.type          = ZONE_TYPE_MATRIX;
    kb_zone.leds_min      = SEMICO_81_NUM_KEYS;
    kb_zone.leds_max      = SEMICO_81_NUM_KEYS;
    kb_zone.leds_count    = SEMICO_81_NUM_KEYS;
    // Set matrix map dimensions
    kb_zone.matrix_map.height = 6;
    kb_zone.matrix_map.width  = 16;

    // Resize map vector and initialize unused slots with 0xFFFFFFFF ((unsigned int)-1)
    kb_zone.matrix_map.map.resize(6 * 16, 0xFFFFFFFF);

    zones.push_back(kb_zone);

    // Create 81 LEDs and populate matrix map
    for(size_t i = 0; i < SEMICO_81_NUM_KEYS; i++)
    {
        led key_led;
        key_led.name  = "Key " + std::to_string(i + 1);
        key_led.value = (unsigned int)i;
        leds.push_back(key_led);
    }

    // Map 81 key linear indices into rows/cols grid
    size_t led_idx = 0;
    for(unsigned int r = 0; r < 6 && led_idx < SEMICO_81_NUM_KEYS; r++)
    {
        for(unsigned int c = 0; c < 16 && led_idx < SEMICO_81_NUM_KEYS; c++)
        {
            zones[0].matrix_map.map[r * 16 + c] = led_idx++;
        }
    }

    SetupColors();
}

void RGBController_Semico81::DeviceUpdateLEDs()
{
    if(modes[active_mode].name != "Direct")
    {
        return;
    }

    if(colors.size() != SEMICO_81_NUM_KEYS)
    {
        LOG_ERROR("[Semico81] Invalid color count: expected %d LEDs, received %zu",
                  SEMICO_81_NUM_KEYS,
                  colors.size());
        return;
    }

    std::vector<uint8_t> rgb_buffer;
    rgb_buffer.reserve(SEMICO_81_NUM_KEYS * 3);

    for(size_t i = 0; i < SEMICO_81_NUM_KEYS; i++)
    {
        rgb_buffer.push_back(RGBGetRValue(colors[i]));
        rgb_buffer.push_back(RGBGetGValue(colors[i]));
        rgb_buffer.push_back(RGBGetBValue(colors[i]));
    }

    if(rgb_buffer.size() != SEMICO_81_NUM_KEYS * 3)
    {
        LOG_ERROR("[Semico81] Invalid RGB frame size after color conversion: expected %d bytes, received %zu",
                  SEMICO_81_NUM_KEYS * 3,
                  rgb_buffer.size());
        return;
    }

    controller->SetDirectFrame(rgb_buffer);
}

void RGBController_Semico81::DeviceUpdateZoneLEDs(int /*zone*/)
{
    DeviceUpdateLEDs();
}

void RGBController_Semico81::DeviceUpdateSingleLED(int /*led*/)
{
    DeviceUpdateLEDs();
}

uint8_t RGBController_Semico81::GetColorIndex(const std::vector<RGBColor>& mode_colors)
{
    if(mode_colors.empty())
    {
        return 0x07; // Default Rainbow
    }

    uint8_t r = RGBGetRValue(mode_colors[0]);
    uint8_t g = RGBGetGValue(mode_colors[0]);
    uint8_t b = RGBGetBValue(mode_colors[0]);

    // Match the device palette: 0x00 Red, 0x01 Green, 0x02 Blue, 0x03 Yellow, 0x04 Cyan, 0x05 Magenta, 0x06 White.
    if(r > 200 && g < 50  && b < 50)  return 0x00; // Red
    if(r < 50  && g > 200 && b < 50)  return 0x01; // Green
    if(r < 50  && g < 50  && b > 200) return 0x02; // Blue
    if(r > 200 && g > 200 && b < 50)  return 0x03; // Yellow
    if(r < 50  && g > 200 && b > 200) return 0x04; // Cyan
    if(r > 200 && g < 50  && b > 200) return 0x05; // Magenta
    if(r > 200 && g > 200 && b > 200) return 0x06; // White

    return 0x07; // Rainbow / Multi-color fallback
}

void RGBController_Semico81::DeviceUpdateMode()
{
    if(modes[active_mode].name == "Direct")
    {
        controller->EnterDirectMode();
        DeviceUpdateLEDs();
    }
    else
    {
        uint8_t mode_id    = (uint8_t)modes[active_mode].value;
        uint8_t brightness = (uint8_t)(modes[active_mode].brightness - 1);
        uint8_t speed      = (uint8_t)(modes[active_mode].speed - 1);
        uint8_t color_idx  = 0x07;

        if(modes[active_mode].color_mode == MODE_COLORS_MODE_SPECIFIC)
        {
            color_idx = GetColorIndex(modes[active_mode].colors);
        }

        controller->SetHardwarePreset(mode_id, brightness, speed, 0x01, color_idx);
    }
}

void RGBController_Semico81::DeviceSaveMode()
{
    if(modes[active_mode].name == "Direct")
    {
        controller->EnterDirectMode();
        DeviceUpdateLEDs();
        controller->SaveToFlash();
    }
    // Note: Hardware presets save state directly to EEPROM when sent
}
