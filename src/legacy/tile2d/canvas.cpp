// The end of a line of objects: mosaic across it, and what was kept beside the pixels.
#include "canvas.hpp"

namespace nue::legacy::tile2d {

// Mosaic across the line comes after all objects: the consoles hold a pixel until the block ends, or until one comes that is no mosaic object's (or is the first that is
// one), or that stands further in front. So an object gets no wider by it, unlike the pixels of a layer. What is held says nothing about the object window.
void Canvas::finish(uint32_t block, uint32_t width) {
    if (!holds_) {
        for (uint32_t x = 0; x < width; ++x) {
            line_[x].priority = front_[kMargin + x];
            line_[x].window = window_[kMargin + x] != 0;
        }
        return;
    }
    ObjectPixel held;
    uint32_t held_last = kNothing;
    for (uint32_t x = 0, counter = 0; x < width; ++x) {
        const uint32_t last = last_[kMargin + x];
        if (counter == 0 || !(last & kMosaic) || !(held_last & kMosaic) || last < held_last) {
            held = line_[x];
            held.priority = uint8_t(held.color ? last & 7 : kNothing);
            held_last = last;
        }
        held.window = window_[kMargin + x] != 0;
        line_[x] = held;
        if (++counter == block) counter = 0;
    }
}

}  // namespace nue::legacy::tile2d
