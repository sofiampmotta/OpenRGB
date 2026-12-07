/*---------------------------------------------------------*\
| Semico81Controller.h                                      |
|                                                           |
|   Driver for Semico based 81-key RGB keyboards            |
|   (such as the FreeWolf F75 / Semico 81 Key)              |
|                                                           |
|   Sofia M / OpenRGB Reverse Engineering       07 Dec 2026 |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <hidapi.h>

#define SEMICO_81_PACKET_SIZE       65      // Report ID (0x00) + 64-byte payload
#define SEMICO_81_PAYLOAD_SIZE      64      // Raw payload length
#define SEMICO_81_NUM_KEYS          81      // Total active RGB keys
#define SEMICO_81_HEARTBEAT_SEC     5       // Sleep-inhibit interval in seconds

#define SEMICO_81_HDR_0             0xAA
#define SEMICO_81_HDR_1             0x55
#define SEMICO_81_HDR_2             0xCC
#define SEMICO_81_HDR_3             0x33

#define SEMICO_81_CMD_PRESET        0x07    // Hardware animation presets
#define SEMICO_81_CMD_SAVE_FLASH    0x0A    // Commit custom direct layout to Flash
#define SEMICO_81_CMD_DIRECT_MODE   0x0B    // Enter direct software streaming mode
#define SEMICO_81_CMD_HEARTBEAT     0x0E    // Watchdog keep-alive

#define SEMICO_81_BANK_START        0xF6
#define SEMICO_81_BANK_END          0xFB

struct SemicoLedSlot
{
    uint8_t cmd;     // Bank command byte (0xF6 - 0xFB)
    uint8_t offset;  // Payload byte offset
};

class Semico81Controller
{
public:
    Semico81Controller(hid_device* dev_handle, const std::string& path, const std::string& dev_name);
    ~Semico81Controller();

    bool          Test();
    std::string   GetLocation();
    std::string   GetDeviceName();

    void          EnterDirectMode();
    void          SetDirectFrame(const std::vector<uint8_t>& rgb_data);
    void          SetHardwarePreset(uint8_t mode_idx, uint8_t brightness, uint8_t speed, uint8_t direction, uint8_t color_idx);
    void          SaveToFlash();
    void          SendHeartbeat();

private:
    hid_device*             dev;
    std::string             location;
    std::string             device_name;
    std::mutex              hid_mutex;
    std::atomic<bool>       keepalive_running;
    std::thread             keepalive_thread;

    void WritePacket(const uint8_t* payload_64);
    void KeepaliveLoop();
};
