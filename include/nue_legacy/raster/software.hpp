// The device that draws on the CPU. It exists to be right and the same everywhere, not to be fast: tests compare its pixels, and it is what a pixel program means when a graphics card disagrees.
//
// Rules: a pixel is drawn when its centre is inside the triangle, with the top-left rule on the edges; values are interpolated with 1 / w; colours are written rounded to nearest; one sample per pixel;
// lines and points are one pixel wide. Source::target works.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <memory>

namespace nue::legacy::raster {

// `presented` sees each frame that is shown, as rgba8 rows without padding, already cut to PresentDesc::source. It may be empty.
using Presented = void (*)(void* user, uint32_t width, uint32_t height, const uint8_t* rgba);
std::unique_ptr<Device> create_software_device(Presented presented = nullptr, void* user = nullptr);

}  // namespace nue::legacy::raster
