// The words that name a picture on the display. AvSetDisplayMode gets one from a table of Direct3D's, which is part of the title:
//
//   bits 30-31  output: 0 television of 480 lines, 1 of 576, 2 high definition, 3 computer monitor
//   bit  29     through a SCART cable;  bit 28  a wide picture;  bits 24-27  analogue outputs that are off
//   bits 16-23  which registers the kernel writes;  bits 8-15  the timing, which decides the size;  bits 0-7  the encoder's settings
//
// The sizes of the timings are those of nxdk's list of modes (lib/hal/video.c, MIT), read there; the table is by timing, so that words that are not in that list have a size too.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::system::av {

struct Mode {
    uint16_t width = 0, height = 0;                         // 0: nothing is shown
    uint8_t refresh = 0;                                    // pictures, or halves of one, per second
    bool interlaced = false, wide = false;
};
bool describe(uint32_t word, Mode& mode);                   // false: a timing that no known word has

}  // namespace nue::legacy::xbox::system::av
