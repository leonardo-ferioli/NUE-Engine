// The controllers of a PlayStation 4 title: libScePad (DualShock 4), and the mouse and the keyboard it may ask for (libSceMouse, libSceImeKeyboard...).
//
//   nue::legacy::ps4::add_input({.input = services.input.get()});              before load_module; `input` is pumped by the program's own loop
#pragma once
#include "nue_legacy/platform/input.hpp"

#include <cstdint>
#include <functional>

namespace nue::legacy::ps4 {

struct InputConfig {
    platform::Input* input = nullptr;      // where the machine's devices are (nue_legacy/platform/nue_window_input.hpp, virtual_gamepad.hpp). Null: nothing is connected
    // How strong the two motors go, 0 to 1 each, of the controller a title calls `user`. Null: no vibration.
    std::function<void(platform::GamepadId pad, float large, float small)> vibrate;
    std::function<void(platform::GamepadId pad, uint8_t r, uint8_t g, uint8_t b)> light_bar;
    uint32_t dead_zone = 0;                // of the sticks, in the title's units (0 to 127), taken off before it sees them; titles have their own
    bool cross_confirms = true;
};
void add_input(const InputConfig& config);

}  // namespace nue::legacy::ps4
