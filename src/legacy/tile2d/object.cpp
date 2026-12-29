// What an entry of object memory says, and where an object's pixels lie.
#include "object.hpp"
#include "tiles.hpp"

namespace nue::legacy::tile2d {
namespace {

// By shape (square, wide, tall) and size. The fourth shape is not to be used; the consoles then draw 8 x 8.
constexpr uint8_t kWidths[4][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}, {8, 8, 8, 8}};
constexpr uint8_t kHeights[4][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}, {8, 8, 8, 8}};

uint32_t half(const uint8_t* p) { return uint32_t(p[0] | p[1] << 8); }

}  // namespace

bool read_object(const uint8_t* attributes, uint32_t n, const ObjectRules& rules, uint32_t y, Object& o) {
    const uint8_t* entry = attributes + n * 8;
    const uint32_t first = half(entry);
    o.turned = first & 0x100;
    const bool doubled = first & 0x200;                                             // without turning, the same bit hides the object
    if (doubled && !o.turned) return false;
    o.mode = ObjectMode(first >> 10 & 3);
    if (o.mode == ObjectMode::Bitmap && !rules.bitmaps) return false;

    const uint32_t second = half(entry + 2), shape = first >> 14, size = second >> 14;
    o.width = kWidths[shape][size];
    o.height = kHeights[shape][size];
    o.area_width = doubled ? o.width * 2 : o.width;
    o.area_height = doubled ? o.height * 2 : o.height;
    const uint32_t top = first & 0xFF;
    o.row = (y - top) & 0xFF;
    if (o.row >= o.area_height) return false;
    // The Game Boy Advance adds in eight bits: an object whose lower end does not fit begins above the screen for it, and has no part below `top`.
    if (rules.top_only && top + o.area_height >= 256 && y >= top) return false;
    o.x = int32_t(second & 0x1FF);
    if (o.x >= 256) o.x -= 512;
    if (o.x + int32_t(o.area_width) <= 0 || o.x >= int32_t(rules.screen_width)) return false;

    o.mosaic = (first & 0x1000) && o.mode != ObjectMode::Window;                    // the object window knows no mosaic
    o.colors256 = first & 0x2000;
    o.mirrored_across = !o.turned && (second & 0x1000);
    o.mirrored_down = !o.turned && (second & 0x2000);
    o.matrix = (second >> 9 & 31) * 32 + 6;
    const uint32_t third = half(entry + 4);
    o.tile = third & 0x3FF;
    o.priority = third >> 10 & 3;
    o.palette = third >> 12;
    return true;
}

ObjectPicture::ObjectPicture(const Object& o, const View& memory, const Palette& palette, const ObjectRules& rules)
    : memory_(memory), rules_(rules), tile_(o.tile), across_(o.width >> 3), colors256_(o.colors256), bitmap_(o.mode == ObjectMode::Bitmap) {
    if (bitmap_) {
        if (rules.bitmap_unit) {
            start_ = o.tile * rules.bitmap_unit;
            stride_ = o.width * 2;
        } else {                                                                    // a number for each 8 x 8 pixels of the sheet
            const uint32_t columns = rules.bitmap_sheet >> 3;
            stride_ = rules.bitmap_sheet * 2;
            start_ = (o.tile & (columns - 1)) * 16 + (o.tile & ~(columns - 1)) / columns * 8 * stride_;
        }
    } else if (!colors256_) colors_ = palette.standard + o.palette * 16;
    else colors_ = palette.extended ? palette.extended + o.palette * 256 : palette.standard;
}

// The address of the eight pixels.
uint32_t ObjectPicture::tile_row(uint32_t column, uint32_t y) const {
    const uint32_t bytes = colors256_ ? 64 : 32, row = y >> 3, inside = (y & 7) * (bytes >> 3);
    if (!rules_.two_dimensional) return tile_ * rules_.tile_unit + (row * across_ + column) * bytes + inside;
    if (!rules_.strict_sheet) return (tile_ + row * 32) * 32 + column * bytes + inside;
    const uint32_t left = colors256_ ? (tile_ & ~1u) + column * 2 : tile_ + column;
    return (((tile_ + row * 32) & 0x3E0) | (left & 0x1F)) * 32 + inside;
}

uint64_t ObjectPicture::numbers(uint32_t column, uint32_t y) const {
    const uint32_t address = tile_row(column, y);
    if ((address & 0x7FFF) < rules_.first_tile * 32) return 0;                      // the bitmap layer's memory: objects read nothing there
    return colors256_ ? row_of_256(memory_, address) : row_of_16(memory_, address);
}

uint16_t ObjectPicture::bitmap_pixel(uint32_t x, uint32_t y) const {
    const uint16_t color = memory_.half(start_ + y * stride_ + x * 2);
    return color & kOpaque ? color : uint16_t(0);
}

uint16_t ObjectPicture::pixel(uint32_t x, uint32_t y) const {
    if (bitmap_) return bitmap_pixel(x, y);
    const uint32_t address = tile_row(x >> 3, y);
    if ((address & 0x7FFF) < rules_.first_tile * 32) return 0;
    if (colors256_) return colored(memory_.byte(address + (x & 7)));
    return colored(memory_.byte(address + (x >> 1 & 3)) >> (x & 1) * 4 & 15);
}

}  // namespace nue::legacy::tile2d
