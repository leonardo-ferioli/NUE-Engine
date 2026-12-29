// The first-run windows: where everything goes in a frame. No graphics module is involved: the result is a list of rectangles.
#pragma once

#include "canvas.hpp"
#include "nue_bootui/bootui.h"

#include <string>
#include <vector>

namespace nue::bootui {

struct Content {
    uint32_t kind = NUE_BOOTUI_MESSAGE;
    std::string game, title, line_a, line_b, line_b_end, code;
    float progress = 0.0f;
};

struct Frame {
    int width = 0, height = 0;      // device pixels
    double time = 0.0;              // seconds on any clock that goes forward
    double title_age = 1.0e9;       // seconds since the title or the kind last changed
    uint32_t scale = 0;             // 0 = from the size
    std::string device;             // right end of the top bar
};

// Device pixels per unit for a frame of this size, and whether it gets the layout for upright and small frames.
uint32_t auto_scale(int width, int height, bool* narrow);

// Appends the rectangles of the frame to `out` and says where things ended up.
void layout(const Content& content, const Frame& frame, std::vector<Quad>& out, nue_bootui_metrics& metrics);

}  // namespace nue::bootui
