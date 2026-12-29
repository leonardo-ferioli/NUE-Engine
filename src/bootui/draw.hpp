// The first-run windows: from the rectangles of a frame to the screen. One implementation per way of drawing; a build without
// the graphics module gets the one that answers NUE_ERR_UNSUPPORTED.
#pragma once

#include "canvas.hpp"
#include "nue/gfx.h"

#include <vector>

namespace nue::bootui {

struct Gpu;                                             // what the implementation keeps on the graphics card

// True when this build can draw.
bool draw_available();

// [render] Submits the rectangles to `view`, whose rectangle, clear colour (`clear_rgba`) and transform it sets. Makes its GPU
// objects on the first call and again when `generation` (of nue_gfx_native) is not the one they were made for.
nue_result draw_frame(Gpu*& gpu, uint16_t view, int width, int height, uint32_t generation, uint32_t clear_rgba, const std::vector<Quad>& quads);

// [render] Lets go of the GPU objects. `device_alive` false: the device is already gone and they went with it.
void draw_release(Gpu*& gpu, bool device_alive);

}  // namespace nue::bootui
