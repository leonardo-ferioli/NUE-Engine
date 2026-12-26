// Keys, touch panel, microphone and lid of the Nintendo DS.
#pragma once
#include "nue_legacy/nds/parts.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::nds {

// NUE's gamepad, keyboard, mouse and fingers. `to_screen`: a point of the window as a pixel of the lower screen, false when it is outside: the program knows where it shows
// that screen (nue_legacy/lcd/screen.hpp, to_picture).
std::unique_ptr<InputSource> create_input(std::function<bool(float x, float y, uint32_t& px, uint32_t& py)> to_screen, uint32_t player = 0);

// The touch controller on the serial bus: raw values of 12 bits, 16 for each pixel. Its calibration points, as they stand in the user settings.
struct Calibration { uint16_t raw_x1 = 0x200, raw_y1 = 0x200, raw_x2 = 0xE00, raw_y2 = 0xA00; uint8_t x1 = 0x21, y1 = 0x21, x2 = 0xE1, y2 = 0xA1; };
std::unique_ptr<SerialDevice> create_touch_controller(InputSource& source);

}  // namespace nue::legacy::nds
