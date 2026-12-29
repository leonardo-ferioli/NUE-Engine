// The two windows, the one that objects cut out, and what is outside of all.
#include "windows.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

// The consoles compare each line and each pixel with the first edge, which opens the window, and with the second, which closes it. So one whose second edge comes first is
// open at both ends of the screen, and one whose edges are the same never opens.
bool between(uint32_t at, uint32_t first, uint32_t second) { return first < second ? at >= first && at < second : first > second && (at >= first || at < second); }

void fill(uint8_t* shown, uint32_t from, uint32_t to, uint8_t layers) {
    if (from < to) std::fill(shown + from, shown + to, layers);
}

}  // namespace

void show_windows(const Composition& c, uint32_t y, uint32_t width, uint8_t* shown) {
    constexpr uint8_t kAll = 0x3F;
    if (!c.windows[0].on && !c.windows[1].on && !c.object_window) {
        std::fill_n(shown, width, kAll);
        return;
    }
    std::fill_n(shown, width, uint8_t(c.outside_layers & kAll));
    if (c.object_window && c.objects) {
        for (uint32_t x = 0; x < width; ++x)
            if ((*c.objects)[x].window) shown[x] = c.object_window_layers & kAll;
    }
    for (int i = 1; i >= 0; --i) {
        const Window& w = c.windows[i];
        if (!w.on || !between(y, w.top, w.bottom)) continue;
        const uint8_t layers = w.layers & kAll;
        if (w.left < w.right) fill(shown, w.left, std::min(w.right, width), layers);
        else if (w.left > w.right) {
            fill(shown, 0, std::min(w.right, width), layers);
            fill(shown, w.left, width, layers);
        }
    }
}

}  // namespace nue::legacy::tile2d
