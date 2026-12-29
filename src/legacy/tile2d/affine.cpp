// Layers that are turned and scaled: a step of (dx, dy) in the layer for each pixel of the line, 8 bits of fraction.
#include "nue_legacy/tile2d/line.hpp"
#include "tiles.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

bool is_power_of_two(uint32_t n) { return n && !(n & (n - 1)); }
// The place in a layer that repeats without end, for the sizes that are no power of two as well (the bitmaps of the Game Boy Advance).
uint32_t repeated(int32_t at, uint32_t size) {
    const int32_t rest = at % int32_t(size);
    return uint32_t(rest < 0 ? rest + int32_t(size) : rest);
}

// `pixel(x, y)` gives the colour of a place inside the layer, or a hole. The consoles' reference registers have 28 bits. Adding in 32 shows the same picture: what they lose
// lies far outside of the largest layer, and is a multiple of its size when it repeats.
template <class Pixel>
void walk(const AffineLayer& layer, uint32_t width, Line& out, Pixel&& pixel) {
    uint32_t x = uint32_t(layer.x), y = uint32_t(layer.y);
    const uint32_t dx = uint32_t(layer.dx), dy = uint32_t(layer.dy);
    if (!layer.wrap) {
        for (uint32_t i = 0; i < width; ++i, x += dx, y += dy) {
            const uint32_t across = uint32_t(int32_t(x) >> 8), down = uint32_t(int32_t(y) >> 8);
            out[i] = across < layer.width && down < layer.height ? pixel(across, down) : uint16_t(0);
        }
    } else if (is_power_of_two(layer.width) && is_power_of_two(layer.height)) {
        for (uint32_t i = 0; i < width; ++i, x += dx, y += dy) out[i] = pixel(x >> 8 & (layer.width - 1), y >> 8 & (layer.height - 1));
    } else {
        for (uint32_t i = 0; i < width; ++i, x += dx, y += dy) out[i] = pixel(repeated(int32_t(x) >> 8, layer.width), repeated(int32_t(y) >> 8, layer.height));
    }
}

uint16_t colored(const uint16_t* colors, uint32_t number) { return number ? uint16_t(colors[number] | kOpaque) : uint16_t(0); }

}  // namespace

void draw_affine(const AffineLayer& layer, const View& memory, const Palette& palette, Mosaic mosaic, uint32_t width, Line& out) {
    width = std::min(width, kMaxWidth);
    const uint32_t across = layer.width >> 3;                                       // tiles in a row of the map
    if (!layer.width || !layer.height) width = 0;
    switch (layer.surface) {
        case Surface::Tiles8:
            walk(layer, width, out, [&](uint32_t x, uint32_t y) {
                const uint32_t tile = memory.byte(layer.map + (y >> 3) * across + (x >> 3));
                return colored(palette.standard, memory.byte(layer.tiles + tile * 64 + (y & 7) * 8 + (x & 7)));
            });
            break;
        case Surface::Tiles16:                                                      // the entries of a text layer, one after the other
            walk(layer, width, out, [&](uint32_t x, uint32_t y) {
                const uint32_t entry = memory.half(layer.map + ((y >> 3) * across + (x >> 3)) * 2);
                const uint32_t column = entry & 0x400 ? 7 - (x & 7) : x & 7, row = entry & 0x800 ? 7 - (y & 7) : y & 7;
                return colored(palette.extended ? palette.extended + (entry >> 12) * 256 : palette.standard, memory.byte(layer.tiles + (entry & 0x3FF) * 64 + row * 8 + column));
            });
            break;
        case Surface::Bitmap8:
            walk(layer, width, out, [&](uint32_t x, uint32_t y) { return colored(palette.standard, memory.byte(layer.tiles + y * layer.width + x)); });
            break;
        case Surface::Bitmap15: {
            const uint16_t always = layer.alpha_bit ? 0 : kOpaque;
            walk(layer, width, out, [&](uint32_t x, uint32_t y) {
                const uint16_t color = uint16_t(memory.half(layer.tiles + (y * layer.width + x) * 2) | always);
                return color & kOpaque ? color : uint16_t(0);
            });
            break;
        }
    }
    std::fill(out.begin() + width, out.end(), uint16_t(0));
    if (layer.mosaic) spread(out, mosaic.width, width);
}

}  // namespace nue::legacy::tile2d
