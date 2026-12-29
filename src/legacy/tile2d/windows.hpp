// Which layers each pixel of a line may show.
#pragma once
#include "nue_legacy/tile2d/line.hpp"

#include <cstdint>

namespace nue::legacy::tile2d {

// `shown`: for each pixel the bits of Window::layers that hold there. Window 0 goes before window 1, that one before the object window, and that before what is outside.
void show_windows(const Composition& c, uint32_t y, uint32_t width, uint8_t* shown);

}  // namespace nue::legacy::tile2d
