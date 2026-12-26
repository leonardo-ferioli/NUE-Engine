// Buttons, circle pads, touch and motion of the Nintendo 3DS from NUE's input.
#pragma once
#include "nue_legacy/n3ds/parts.hpp"

#include <memory>

namespace nue::legacy::n3ds {
// `to_screen`: a point of the window as a pixel of the lower screen, false when it is outside: the program knows where it shows that screen.
std::unique_ptr<HidSource> create_hid(std::function<bool(float x, float y, uint32_t& px, uint32_t& py)> to_screen, uint32_t player = 0);
}  // namespace nue::legacy::n3ds
