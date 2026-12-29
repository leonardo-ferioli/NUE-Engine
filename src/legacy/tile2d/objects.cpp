// The objects of a line: all 128 in their order, each over what the ones before it left.
#include "nue_legacy/tile2d/line.hpp"
#include "canvas.hpp"
#include "object.hpp"
#include "tiles.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

// The part of an object that a line shows: a row of its area, columns `from` to `to`.
struct Strip { uint32_t row, from, to; };

int32_t matrix_number(const uint8_t* attributes, uint32_t at) { return int16_t(attributes[at] | attributes[at + 1] << 8); }

// The first `count` of eight.
uint64_t first_ones(uint32_t count) { return kMasks >> (8 - count) * 8; }

// The picture turns about the middle of the area.
void draw_turned(const Object& o, const uint8_t* attributes, const ObjectPicture& picture, const Brush& brush, const Strip& strip, Canvas& canvas) {
    const uint32_t dx = uint32_t(matrix_number(attributes, o.matrix)), dy = uint32_t(matrix_number(attributes, o.matrix + 16));
    const int32_t dmx = matrix_number(attributes, o.matrix + 8), dmy = matrix_number(attributes, o.matrix + 24);
    const int32_t right = int32_t(strip.from) - int32_t(o.area_width / 2), below = int32_t(strip.row) - int32_t(o.area_height / 2);
    uint32_t x = uint32_t(int32_t(dx) * right + dmx * below + int32_t(o.width << 7)), y = uint32_t(int32_t(dy) * right + dmy * below + int32_t(o.height << 7));
    for (uint32_t column = strip.from; column < strip.to; column += 8) {
        const uint32_t count = std::min(strip.to - column, 8u);
        const int32_t place = o.x + int32_t(column);
        if (!canvas.has_room(brush, place, first_ones(count))) {
            x += dx * 8;
            y += dy * 8;
            continue;
        }
        uint16_t colors[8];
        uint64_t inside = 0, opaque = 0;
        for (uint32_t i = 0; i < count; ++i, x += dx, y += dy) {
            const uint32_t across = uint32_t(int32_t(x) >> 8), down = uint32_t(int32_t(y) >> 8);
            if (across >= o.width || down >= o.height) continue;                    // beside the picture there is nothing, not even a hole
            colors[i] = picture.pixel(across, down);
            inside |= 0x80ull << i * 8;
            opaque |= uint64_t(colors[i] >> 15) << (i * 8 + 7);
        }
        if (inside) canvas.put(brush, place, inside, opaque, [&](uint32_t i) { return colors[i]; });
    }
}

void draw_straight(const Object& o, const ObjectPicture& picture, const Brush& brush, const Strip& strip, Canvas& canvas) {
    const uint32_t down = o.mirrored_down ? o.height - 1 - strip.row : strip.row;
    for (uint32_t tile = strip.from >> 3; tile * 8 < strip.to; ++tile) {
        const uint32_t column = tile * 8;
        const int32_t place = o.x + int32_t(column);
        uint64_t inside = first_ones(std::min(strip.to - column, 8u));
        if (column < strip.from) inside &= ~0ull << (strip.from - column) * 8;
        if (!canvas.has_room(brush, place, inside)) continue;
        if (o.mode == ObjectMode::Bitmap) {
            uint16_t colors[8];
            uint64_t opaque = 0;
            for (uint32_t i = 0; i < 8; ++i) {
                colors[i] = picture.pixel(o.mirrored_across ? o.width - 1 - column - i : column + i, down);
                opaque |= uint64_t(colors[i] >> 15) << (i * 8 + 7);
            }
            canvas.put(brush, place, inside, opaque, [&](uint32_t i) { return colors[i]; });
            continue;
        }
        uint64_t numbers = picture.numbers(o.mirrored_across ? (o.width >> 3) - 1 - tile : tile, down);
        if (o.mirrored_across) numbers = turned(numbers);
        canvas.put(brush, place, inside, mask_of_numbers(numbers), [&](uint32_t i) { return picture.color(uint32_t(numbers >> i * 8) & 0xFF); });
    }
}

}  // namespace

// Time, where rules.cycles limits it: 2 cycles to look at an entry that has nothing on this line; an object costs a cycle for each pixel of its width, a turned one 10 and
// two for each pixel of its area. What lies left of the screen costs nothing (for an object that is not turned, by pairs of pixels), what lies right of it does. The
// object at which the time ends is drawn as far as it goes.
void draw_objects(const uint8_t* attributes, const View& memory, const Palette& palette, const ObjectRules& rules, Mosaic mosaic, uint32_t y, ObjectLine& out) {
    y &= 0xFF;
    const uint32_t screen = std::min(rules.screen_width, kMaxWidth), above = rows_down(mosaic, y);
    Canvas canvas(out, mosaic.width > 1);
    uint32_t used = 0;
    for (uint32_t n = 0; n < 128; ++n) {
        if (rules.cycles && used >= rules.cycles) break;
        Object o;
        if (!read_object(attributes, n, rules, y, o)) {
            used += 2;
            continue;
        }
        Strip strip{o.row, o.x < 0 ? uint32_t(-o.x) : 0, o.area_width};
        const uint32_t free = o.turned ? strip.from : strip.from & ~1u, columns = o.area_width - free;
        if (rules.cycles) {
            const uint32_t left = rules.cycles - used, drawn = !o.turned ? left : left > 10 ? (left - 10) / 2 : 0;
            strip.to = std::min(strip.to, free + drawn);
        }
        used += o.turned ? 10 + columns * 2 : columns;
        strip.to = std::min(strip.to, uint32_t(int32_t(screen) - o.x));
        if (o.mosaic) strip.row -= std::min(o.row, above);                          // a block that began above the object shows its first row

        Brush brush;
        brush.priority = o.priority;
        brush.window = o.mode == ObjectMode::Window;
        brush.blended = o.mode == ObjectMode::Blended;
        brush.mosaic = o.mosaic;
        brush.holes_raise = !rules.order_by_priority;
        if (o.mode == ObjectMode::Bitmap) {                                         // it has colours of its own, and the palette's field is its alpha
            if (!o.palette) continue;
            brush.alpha = uint8_t(o.palette + 1);
        }
        const ObjectPicture picture(o, memory, palette, rules);
        if (o.turned) draw_turned(o, attributes, picture, brush, strip, canvas);
        else draw_straight(o, picture, brush, strip, canvas);
    }
    canvas.finish(mosaic.width, screen);
}

}  // namespace nue::legacy::tile2d
