// The keys of the Game Boy Advance from NUE's input, and the devices in cartridges.
#pragma once
#include "nue_legacy/gba/parts.hpp"

#include <memory>

namespace nue::legacy::gba {

enum Key : uint16_t { kKeyA = 1, kKeyB = 2, kKeySelect = 4, kKeyStart = 8, kKeyRight = 16, kKeyLeft = 32, kKeyUp = 64, kKeyDown = 128, kKeyR = 256, kKeyL = 512 };
// Opposite directions cannot be held together on the console: both go when both are there.
uint16_t possible(uint16_t held);

std::unique_ptr<Keys> create_keys(uint32_t player = 0);                                     // gamepad and keyboard, nue/input.h

// Where the devices get what they measure; the defaults answer from NUE's sensors and the host's clock. Times and values are the caller's in tests.
struct DeviceSource {
    virtual ~DeviceSource() = default;
    virtual int64_t local_time() = 0;                                                       // seconds since 1970, in local time
    virtual uint8_t light() = 0;                                                            // 0 dark, 255 bright
    virtual int16_t rotation() = 0;                                                         // gyroscope around the screen's normal, around 0
    virtual void tilt(float& x, float& y) = 0;                                              // in g
    virtual void rumble(bool on) = 0;
};
DeviceSource& default_device_source();
std::unique_ptr<CartridgeDevice> create_clock(DeviceSource& source);                        // Seiko S-3511
std::unique_ptr<CartridgeDevice> create_light_sensor(DeviceSource& source, bool with_clock);
std::unique_ptr<CartridgeDevice> create_gyroscope(DeviceSource& source, bool with_rumble);
std::unique_ptr<CartridgeDevice> create_accelerometer(DeviceSource& source);
std::unique_ptr<CartridgeDevice> create_rumble(DeviceSource& source);

}  // namespace nue::legacy::gba
