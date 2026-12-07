/*---------------------------------------------------------*\
| Semico81ControllerDetect.cpp                              |
|                                                           |
|   Detector for Semico based 81-key RGB keyboards          |
|   (such as the FreeWolf F75 / Semico 81 Key)              |
|                                                           |
|   Sofia M / OpenRGB Reverse Engineering       07 Dec 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "DetectionManager.h"
#include "Semico81Controller.h"
#include "RGBController_Semico81.h"

#define SEMICO_VID        0x1A2C
#define SEMICO_81_PID     0xA073

DetectedControllers DetectSemico81Controllers(hid_device_info* info, const std::string& name)
{
    DetectedControllers detected_controllers;
    hid_device*         dev;

    dev = hid_open_path(info->path);

    if(dev)
    {
        Semico81Controller* controller = new Semico81Controller(dev, info->path, name);

        if(controller->Test())
        {
            RGBController_Semico81* rgb_controller = new RGBController_Semico81(controller);
            detected_controllers.push_back(rgb_controller);
        }
        else
        {
            delete controller;
        }
    }

    return detected_controllers;
}

REGISTER_HID_DETECTOR_IP("Semico 81 Key Keyboard", DetectSemico81Controllers, SEMICO_VID, SEMICO_81_PID, 1, 0xFF02);
