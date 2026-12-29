// The look of the first-run windows as data: the palette, the dot matrix and the wordmark. All of it comes from the generator
// of the README figures (bootui_tables.inc, written by tools/readme_assets/gen_bootui_tables.py), except the three colours noted.
#pragma once

#include <cstdint>

namespace nue::bootui {

struct Palette {
    uint32_t bg, panel, line, dim, mute, soft, ink, amber, hot;     // the figures' own
    uint32_t box;        // the inside of a window: a step above bg, below panel
    uint32_t grid;       // the dots of the background (the pattern of the figures)
    uint32_t light;      // the crest of the wave that runs along the lit part of the bar
};
const Palette& palette();

// Seven rows of five bits (bit 4 is the left column) for a letter as canvas.hpp numbers them.
const uint8_t* glyph_rows(uint8_t letter);

struct Logo {
    const uint16_t (*runs)[3];      // row, first column, column after the last
    uint32_t count;
    uint16_t cols, rows, every;     // size of the wordmark's grid; one row out of `every` is listed
};
const Logo& logo();

}  // namespace nue::bootui
