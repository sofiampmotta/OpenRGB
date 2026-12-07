/*---------------------------------------------------------*\
| Semico81Controller.cpp                                    |
|                                                           |
|   Driver for Semico based 81-key RGB keyboards            |
|   (such as the FreeWolf F75 / Semico 81 Key)              |
|                                                           |
|   Sofia M / OpenRGB Reverse Engineering       07 Dec 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "Semico81Controller.h"
#include "LogManager.h"
#include "StringUtils.h"
#include <cstring>

// Exact 81 LED slot mappings calibrated for the Semico 81-Key layout
static const SemicoLedSlot LED_SLOTS[SEMICO_81_NUM_KEYS] = {
    // 0xF6 (15 LEDs)
    {0xF6, 14}, {0xF6, 17}, {0xF6, 20}, {0xF6, 23}, {0xF6, 26},
    {0xF6, 29}, {0xF6, 32}, {0xF6, 35}, {0xF6, 38}, {0xF6, 41},
    {0xF6, 44}, {0xF6, 47}, {0xF6, 50}, {0xF6, 53}, {0xF6, 56},
    // 0xF7 (14 LEDs)
    {0xF7, 5},  {0xF7, 8},  {0xF7, 11}, {0xF7, 14}, {0xF7, 17},
    {0xF7, 20}, {0xF7, 23}, {0xF7, 26}, {0xF7, 29}, {0xF7, 32},
    {0xF7, 35}, {0xF7, 38}, {0xF7, 44}, {0xF7, 47},
    // 0xF8 (13 LEDs)
    {0xF8, 20}, {0xF8, 23}, {0xF8, 26}, {0xF8, 29}, {0xF8, 32},
    {0xF8, 35}, {0xF8, 38}, {0xF8, 41}, {0xF8, 44}, {0xF8, 47},
    {0xF8, 50}, {0xF8, 53}, {0xF8, 56},
    // 0xF9 (17 LEDs)
    {0xF9, 5},  {0xF9, 8},  {0xF9, 11}, {0xF9, 14}, {0xF9, 17},
    {0xF9, 20}, {0xF9, 23}, {0xF9, 26}, {0xF9, 29}, {0xF9, 32},
    {0xF9, 35}, {0xF9, 38}, {0xF9, 41}, {0xF9, 44}, {0xF9, 47},
    {0xF9, 50}, {0xF9, 53},
    // 0xFA (12 LEDs)
    {0xFA, 23}, {0xFA, 26}, {0xFA, 29}, {0xFA, 32}, {0xFA, 35},
    {0xFA, 38}, {0xFA, 41}, {0xFA, 44}, {0xFA, 47}, {0xFA, 50},
    {0xFA, 53}, {0xFA, 56},
    // 0xFB (10 LEDs)
    {0xFB, 5},  {0xFB, 8},  {0xFB, 11}, {0xFB, 14}, {0xFB, 17},
    {0xFB, 26}, {0xFB, 29}, {0xFB, 32}, {0xFB, 35}, {0xFB, 38}
};

Semico81Controller::Semico81Controller(hid_device* dev_handle, const std::string& path, const std::string& dev_name)
{
    dev               = dev_handle;
    location          = path;
    device_name       = dev_name.empty() ? "Semico 81 Key Keyboard" : dev_name;
    keepalive_running = true;

    wchar_t name_string[255];
    if(hid_get_product_string(dev, name_string, 255) == 0 && name_string[0] != L'\0')
    {
        device_name = StringUtils::wstring_to_string(name_string);
    }

    keepalive_thread = std::thread(&Semico81Controller::KeepaliveLoop, this);
}

Semico81Controller::~Semico81Controller()
{
    keepalive_running = false;
    if(keepalive_thread.joinable())
    {
        keepalive_thread.join();
    }

    std::lock_guard<std::mutex> lock(hid_mutex);
    if(dev)
    {
        hid_close(dev);
        dev = nullptr;
    }
}

bool Semico81Controller::Test()
{
    return (dev != nullptr);
}

std::string Semico81Controller::GetLocation()
{
    return location;
}

std::string Semico81Controller::GetDeviceName()
{
    return device_name;
}

void Semico81Controller::WritePacket(const uint8_t* payload_64)
{
    uint8_t packet[SEMICO_81_PACKET_SIZE];
    packet[0] = 0x00; // Report ID
    memcpy(&packet[1], payload_64, SEMICO_81_PAYLOAD_SIZE);

    std::lock_guard<std::mutex> lock(hid_mutex);
    if(dev)
    {
        const int bytes_written = hid_write(dev, packet, SEMICO_81_PACKET_SIZE);
        if(bytes_written == SEMICO_81_PACKET_SIZE)
        {
            if(payload_64[4] == SEMICO_81_CMD_PRESET
            || payload_64[4] == SEMICO_81_CMD_SAVE_FLASH
            || payload_64[4] == SEMICO_81_CMD_DIRECT_MODE)
            {
                LOG_DEBUG("[Semico81] HID write completed for command 0x%02X",
                          payload_64[4]);
            }
            return;
        }

#ifdef __linux__
        if(bytes_written < 0)
        {
            LOG_DEBUG("[Semico81] 65-byte HID write failed (command 0x%02X): %ls; trying raw 64-byte payload",
                      payload_64[4],
                      hid_error(dev));

            const int raw_bytes_written = hid_write(dev, payload_64, SEMICO_81_PAYLOAD_SIZE);
            if(raw_bytes_written == SEMICO_81_PAYLOAD_SIZE)
            {
                LOG_DEBUG("[Semico81] Raw 64-byte HID write succeeded (command 0x%02X)", payload_64[4]);
                return;
            }

            LOG_ERROR("[Semico81] Raw 64-byte HID write failed or was short for command 0x%02X "
                      "(wrote %d of %d bytes): %ls",
                      payload_64[4],
                      raw_bytes_written,
                      SEMICO_81_PAYLOAD_SIZE,
                      hid_error(dev));
            return;
        }
#endif

        LOG_ERROR("[Semico81] 65-byte HID write failed or was short for command 0x%02X "
                  "(wrote %d of %d bytes): %ls",
                  payload_64[4],
                  bytes_written,
                  SEMICO_81_PACKET_SIZE,
                  hid_error(dev));
    }
}

void Semico81Controller::KeepaliveLoop()
{
    while(keepalive_running)
    {
        for(int i = 0; i < SEMICO_81_HEARTBEAT_SEC * 10 && keepalive_running; i++)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        if(keepalive_running)
        {
            SendHeartbeat();
        }
    }
}

void Semico81Controller::SendHeartbeat()
{
    uint8_t payload[SEMICO_81_PAYLOAD_SIZE] = {
        SEMICO_81_HDR_0, SEMICO_81_HDR_1, SEMICO_81_HDR_2, SEMICO_81_HDR_3,
        SEMICO_81_CMD_HEARTBEAT
    };
    WritePacket(payload);
}

void Semico81Controller::EnterDirectMode()
{
    uint8_t payload[SEMICO_81_PAYLOAD_SIZE] = {
        SEMICO_81_HDR_0, SEMICO_81_HDR_1, SEMICO_81_HDR_2, SEMICO_81_HDR_3,
        SEMICO_81_CMD_DIRECT_MODE
    };
    WritePacket(payload);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void Semico81Controller::SetDirectFrame(const std::vector<uint8_t>& rgb_data)
{
    if(rgb_data.size() != SEMICO_81_NUM_KEYS * 3)
    {
        LOG_ERROR("[Semico81] Invalid direct frame size: expected %d bytes, received %zu",
                  SEMICO_81_NUM_KEYS * 3,
                  rgb_data.size());
        return;
    }

    uint8_t buffers[6][SEMICO_81_PAYLOAD_SIZE];
    for(int i = 0; i < 6; i++)
    {
        memset(buffers[i], 0, SEMICO_81_PAYLOAD_SIZE);
        buffers[i][0] = SEMICO_81_HDR_0;
        buffers[i][1] = SEMICO_81_HDR_1;
        buffers[i][2] = SEMICO_81_HDR_2;
        buffers[i][3] = SEMICO_81_HDR_3;
        buffers[i][4] = SEMICO_81_BANK_START + i;
    }

    for(size_t i = 0; i < SEMICO_81_NUM_KEYS; i++)
    {
        uint8_t bank_idx = LED_SLOTS[i].cmd - SEMICO_81_BANK_START;
        uint8_t offset   = LED_SLOTS[i].offset;

        buffers[bank_idx][offset]     = rgb_data[i * 3];     // R
        buffers[bank_idx][offset + 1] = rgb_data[i * 3 + 1]; // G
        buffers[bank_idx][offset + 2] = rgb_data[i * 3 + 2]; // B
    }

    for(int i = 0; i < 6; i++)
    {
        WritePacket(buffers[i]);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
}

void Semico81Controller::SetHardwarePreset(uint8_t mode_idx, uint8_t brightness, uint8_t speed, uint8_t direction, uint8_t color_idx)
{
    uint8_t payload[SEMICO_81_PAYLOAD_SIZE] = {
        SEMICO_81_HDR_0, SEMICO_81_HDR_1, SEMICO_81_HDR_2, SEMICO_81_HDR_3,
        SEMICO_81_CMD_PRESET,
        mode_idx,
        brightness,
        speed,
        direction,
        color_idx
    };

    WritePacket(payload);
}

void Semico81Controller::SaveToFlash()
{
    uint8_t payload[SEMICO_81_PAYLOAD_SIZE] = {
        SEMICO_81_HDR_0, SEMICO_81_HDR_1, SEMICO_81_HDR_2, SEMICO_81_HDR_3,
        SEMICO_81_CMD_SAVE_FLASH
    };

    LOG_DEBUG("[Semico81] Saving current direct frame to flash");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    WritePacket(payload);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
}
