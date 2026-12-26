// The two USB controllers of the Xbox with what is plugged in: gamepads, from NUE's input module or from a test. The controller driver is part of the game and speaks to
// these registers.
//
//   input::Usb usb(bridge);
//   bridge.attach(kUsb0Base, kUsbSize, usb.controller(0));  bridge.attach(kUsb1Base, kUsbSize, usb.controller(1));
#pragma once
#include "nue_legacy/xbox/device.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::xbox::input {

// The console's own controller. Its face buttons are analogue.
struct Pad {
    bool connected = false;
    bool up = false, down = false, left = false, right = false, start = false, back = false, left_stick = false, right_stick = false;
    uint8_t a = 0, b = 0, x = 0, y = 0, black = 0, white = 0, left_trigger = 0, right_trigger = 0;
    int16_t left_x = 0, left_y = 0, right_x = 0, right_y = 0;       // up and right are positive
};

struct UsbConfig {
    // Of a port, 0 to 3. Null: NUE's gamepads in the order they were connected. Called on the processor's thread, up to 250 times a second.
    std::function<Pad(unsigned port)> pad = {};
    std::function<void(unsigned port, uint16_t left, uint16_t right)> rumble = {};      // null: the same gamepad's
};

class Usb {
public:
    explicit Usb(DeviceHost& host, UsbConfig config = {});
    ~Usb();
    Device& controller(unsigned number);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::xbox::input
