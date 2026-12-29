// One of the 128 objects as a line meets it.
#pragma once
#include "nue_legacy/tile2d/line.hpp"

#include <cstdint>

namespace nue::legacy::tile2d {

enum class ObjectMode : uint8_t { Normal, Blended, Window, Bitmap };

struct Object {
    int32_t x = 0;                              // of its area on the screen
    uint32_t width = 0, height = 0;             // of its picture
    uint32_t area_width = 0, area_height = 0;   // of what is drawn: twice as much for a turned object of double size
    uint32_t row = 0;                           // of the area, on this line
    ObjectMode mode = ObjectMode::Normal;
    bool turned = false, mosaic = false, colors256 = false;
    bool mirrored_across = false, mirrored_down = false;
    uint32_t matrix = 0;                        // where its first number lies in object memory
    uint32_t tile = 0, priority = 0, palette = 0;
};

// Reads object `n` for line `y` (0 to 255). false: the line does not meet it.
bool read_object(const uint8_t* attributes, uint32_t n, const ObjectRules& rules, uint32_t y, Object& o);

// Where the pixels of an object's picture lie.
class ObjectPicture {
public:
    ObjectPicture(const Object& o, const View& memory, const Palette& palette, const ObjectRules& rules);

    // Eight pixels from (column * 8, y) on, the leftmost one in the lowest byte: colour numbers, 0 is a hole. For tiles.
    uint64_t numbers(uint32_t column, uint32_t y) const;
    uint16_t colored(uint32_t number) const { return number ? uint16_t(colors_[number] | kOpaque) : uint16_t(0); }
    // One pixel of either kind: a colour with kOpaque, or 0.
    uint16_t pixel(uint32_t x, uint32_t y) const;

private:
    uint32_t tile_row(uint32_t column, uint32_t y) const;
    uint16_t bitmap_pixel(uint32_t x, uint32_t y) const;

    const View& memory_;
    const ObjectRules& rules_;
    const uint16_t* colors_ = nullptr;
    uint32_t tile_ = 0, across_ = 0;            // tiles side by side
    uint32_t start_ = 0, stride_ = 0;           // bitmaps: bytes
    bool colors256_ = false, bitmap_ = false;
};

}  // namespace nue::legacy::tile2d
