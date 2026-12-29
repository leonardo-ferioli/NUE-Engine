// One of the 128 objects as a line meets it, and where the pixels of its picture lie.
#pragma once
#include "nue_legacy/tile2d/line.hpp"
#include "tiles.hpp"

#include <cstdint>

namespace nue::legacy::tile2d {

enum class ObjectMode : uint8_t { Normal, Blended, Window, Bitmap };

struct Object {                                 // without values of its own: 128 of them lie on the stack for each line
    int32_t x;                                  // of its area on the screen
    uint32_t width, height;                     // of its picture
    uint32_t area_width, area_height;           // of what is drawn: twice as much for a turned object of double size
    uint32_t row;                               // of the area, on this line
    uint32_t matrix;                            // where its first number lies in object memory
    uint32_t tile, priority, palette;
    ObjectMode mode;
    bool turned, mosaic, colors256;
    bool mirrored_across, mirrored_down;
};

// Reads object `n` for line `y` (0 to 255). false: the line does not meet it, and `o` is not filled.
bool read_object(const uint8_t* attributes, uint32_t n, const ObjectRules& rules, uint32_t y, Object& o);

class ObjectPicture {
public:
    ObjectPicture(const Object& o, const View& memory, const Palette& palette, const ObjectRules& rules);

    // For tiles: the numbers of eight pixels from (column * 8, y) on, the leftmost one in the lowest byte; 0 is a hole.
    uint64_t numbers(uint32_t column, uint32_t y) const {
        const uint32_t address = tile_row(column, y);
        if (is_layer(address)) return 0;
        return colors256_ ? row_of_256(memory_, address) : row_of_16(memory_, address);
    }
    uint16_t color(uint32_t number) const { return colored(colors_, number); }
    // One pixel of either kind: a colour with kOpaque, or 0.
    uint16_t pixel(uint32_t x, uint32_t y) const {
        if (bitmap_) {
            const uint16_t color = memory_.half(start_ + y * stride_ + x * 2);
            return color & kOpaque ? color : uint16_t(0);
        }
        const uint32_t address = tile_row(x >> 3, y);
        if (is_layer(address)) return 0;
        return color(colors256_ ? memory_.byte(address + (x & 7)) : memory_.byte(address + (x >> 1 & 3)) >> (x & 1) * 4 & 15);
    }

private:
    // The address of eight pixels.
    uint32_t tile_row(uint32_t column, uint32_t y) const {
        const uint32_t bytes = colors256_ ? 64 : 32, row = y >> 3, inside = (y & 7) * (bytes >> 3);
        if (!rules_.two_dimensional) return tile_ * rules_.tile_unit + (row * across_ + column) * bytes + inside;
        if (!rules_.strict_sheet) return (tile_ + row * 32) * 32 + column * bytes + inside;
        const uint32_t left = colors256_ ? (tile_ & ~1u) + column * 2 : tile_ + column;
        return (((tile_ + row * 32) & 0x3E0) | (left & 0x1F)) * 32 + inside;
    }
    // In the bitmap modes of the Game Boy Advance the layer has the lower half of the objects' memory, and objects read nothing there.
    bool is_layer(uint32_t address) const { return (address & 0x7FFF) < rules_.first_tile * 32; }

    const View& memory_;
    const ObjectRules& rules_;
    const uint16_t* colors_ = nullptr;
    uint32_t tile_ = 0, across_ = 0;            // tiles side by side
    uint32_t start_ = 0, stride_ = 0;           // bitmaps: bytes
    bool colors256_ = false, bitmap_ = false;
};

}  // namespace nue::legacy::tile2d
