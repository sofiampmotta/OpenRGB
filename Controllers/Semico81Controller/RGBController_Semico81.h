/*---------------------------------------------------------*\
| RGBController_Semico81.h                                  |
|                                                           |
|   RGBController implementation for Semico 81-key RGB      |
|   keyboards (such as the FreeWolf F75)                    |
|                                                           |
|   Sofia M / OpenRGB Reverse Engineering       07 Dec 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "RGBController.h"
#include "Semico81Controller.h"

class RGBController_Semico81 : public RGBController
{
public:
    RGBController_Semico81(Semico81Controller* controller_ptr);
    ~RGBController_Semico81();

    void        SetupZones();

    void        DeviceUpdateLEDs();
    void        DeviceUpdateZoneLEDs(int zone);
    void        DeviceUpdateSingleLED(int led);

    void        DeviceUpdateMode();
    void        DeviceSaveMode();

    uint8_t     GetColorIndex(const std::vector<RGBColor>& colors);

private:
    Semico81Controller* controller;
};
