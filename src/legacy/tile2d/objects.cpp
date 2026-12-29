// The objects of a line: all 128 in their order, each over what the ones before it left.
#include "nue_legacy/tile2d/line.hpp"
#include "object.hpp"
#include "tiles.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

// The line while it is put together: `out` holds the pixels, and here is which of them a mosaic object touched last. A hole keeps the priority of who touched it: mosaic
// across the line asks for both.
struct Canvas {
    ObjectLine& line;
    std::array<bool, kMaxWidth> mosaic{};
};

struct Brush {
    uint8_t priority = 0, alpha = 0;
    bool window = false, blended = false, mosaic = false;
    bool holes_raise = false;                                                       // Game Boy Advance (ObjectRules::order_by_priority)

    // `color` with kOpaque, or 0 for a hole of the object.
    void put(Canvas& canvas, uint32_t x, uint16_t color) const {
        ObjectPixel& pixel = canvas.line[x];
        if (window) {
            if (color) {
                pixel.window = true;
                return;
            }
            if (!holes_raise) return;                                               // on the Game Boy Advance a hole of the object window is one like any other
        }
        if (pixel.color) {
            if (priority >= pixel.priority || (!color && !holes_raise)) return;
        }
        if (color) {
            pixel.color = color;
            pixel.alpha = alpha;
            pixel.blended = blended;
        }
        pixel.priority = priority;
        canvas.mosaic[x] = mosaic;
    }
};

int32_t matrix_number(const uint8_t* attributes, uint32_t at) { return int16_t(attributes[at] | attributes[at + 1] << 8); }

// Columns `from` to `to` of a turned object's area. The picture turns about the middle of the area.
void draw_turned(const Object& o, const uint8_t* attributes, const ObjectPicture& picture, const Brush& brush, uint32_t row, uint32_t from, uint32_t to, Canvas& canvas) {
    const int32_t dx = matrix_number(attributes, o.matrix), dmx = matrix_number(attributes, o.matrix + 8);
    const int32_t dy = matrix_number(attributes, o.matrix + 16), dmy = matrix_number(attributes, o.matrix + 24);
    const int32_t right = int32_t(from) - int32_t(o.area_width / 2), below = int32_t(row) - int32_t(o.area_height / 2);
    int32_t x = dx * right + dmx * below + int32_t(o.width << 7), y = dy * right + dmy * below + int32_t(o.height << 7);
    for (uint32_t column = from; column < to; ++column, x += dx, y += dy) {
        const uint32_t across = uint32_t(x >> 8), down = uint32_t(y >> 8);
        if (across < o.width && down < o.height) brush.put(canvas, uint32_t(o.x + int32_t(column)), picture.pixel(across, down));
    }
}

void draw_straight(const Object& o, const ObjectPicture& picture, const Brush& brush, uint32_t row, uint32_t from, uint32_t to, bool holes_count, Canvas& canvas) {
    const uint32_t down = o.mirrored_down ? o.height - 1 - row : row;
    if (o.mode == ObjectMode::Bitmap) {
        for (uint32_t column = from; column < to; ++column)
            brush.put(canvas, uint32_t(o.x + int32_t(column)), picture.pixel(o.mirrored_across ? o.width - 1 - column : column, down));
        return;
    }
    for (uint32_t tile = from >> 3; tile * 8 < to; ++tile) {
        uint64_t numbers = picture.numbers(o.mirrored_across ? (o.width >> 3) - 1 - tile : tile, down);
        if (!numbers && !holes_count) continue;
        if (o.mirrored_across) numbers = turned(numbers);
        const uint32_t last = std::min(to, tile * 8 + 8);
        for (uint32_t column = std::max(from, tile * 8); column < last; ++column)
            brush.put(canvas, uint32_t(o.x + int32_t(column)), picture.colored(uint32_t(numbers >> (column & 7) * 8) & 0xFF));
    }
}

// Mosaic across the line comes after all objects: the consoles hold a pixel until the block ends, or until one comes that is no mosaic object's (or is the first that is
// one), or that stands further in front. So an object gets no wider by it, unlike the pixels of a layer.
void hold_pixels(const Canvas& canvas, uint32_t block, uint32_t width) {
    ObjectPixel held;
    bool held_mosaic = false;
    for (uint32_t x = 0, counter = 0; x < width; ++x) {
        ObjectPixel& pixel = canvas.line[x];
        if (counter == 0 || !canvas.mosaic[x] || !held_mosaic || pixel.priority < held.priority) {
            held = pixel;
            held_mosaic = canvas.mosaic[x];
        }
        held.window = pixel.window;
        pixel = held;
        if (++counter == block) counter = 0;
    }
}

}  // namespace

// Time, where rules.cycles limits it: 2 cycles to look at an entry that has nothing on this line; an object costs a cycle for each pixel of its width, a turned one 10 and
// two for each pixel of its area. What lies left of the screen costs nothing (for an object that is not turned, by pairs of pixels), what lies right of it does. The
// object at which the time ends is drawn as far as it goes.
void draw_objects(const uint8_t* attributes, const View& memory, const Palette& palette, const ObjectRules& rules, Mosaic mosaic, uint32_t y, ObjectLine& out) {
    out.fill(ObjectPixel{});
    Canvas canvas{out};
    y &= 0xFF;
    const uint32_t screen = std::min(rules.screen_width, kMaxWidth), above = rows_down(mosaic, y);
    const bool holes_count = !rules.order_by_priority || mosaic.width > 1;
    uint32_t used = 0;
    for (uint32_t n = 0; n < 128; ++n) {
        if (rules.cycles && used >= rules.cycles) break;
        Object o;
        if (!read_object(attributes, n, rules, y, o)) {
            used += 2;
            continue;
        }
        uint32_t from = o.x < 0 ? uint32_t(-o.x) : 0, to = o.area_width;
        const uint32_t paid = o.turned ? from : from & ~1u, columns = o.area_width - paid;
        if (rules.cycles) {
            const uint32_t left = rules.cycles - used, drawn = !o.turned ? left : left > 10 ? (left - 10) / 2 : 0;
            to = std::min(to, paid + drawn);
        }
        used += o.turned ? 10 + columns * 2 : columns;
        to = std::min(to, uint32_t(int32_t(screen) - o.x));

        Brush brush;
        brush.priority = uint8_t(o.priority);
        brush.window = o.mode == ObjectMode::Window;
        brush.blended = o.mode == ObjectMode::Blended;
        brush.mosaic = o.mosaic;
        brush.holes_raise = !rules.order_by_priority;
        if (o.mode == ObjectMode::Bitmap) {                                         // it has colours of its own, and the palette's field is its alpha
            if (!o.palette) continue;
            brush.alpha = uint8_t(o.palette + 1);
        }
        const ObjectPicture picture(o, memory, palette, rules);
        const uint32_t row = o.mosaic ? o.row - std::min(o.row, above) : o.row;     // a block that began above the object shows its first row
        if (o.turned) draw_turned(o, attributes, picture, brush, row, from, to, canvas);
        else draw_straight(o, picture, brush, row, from, to, holes_count, canvas);
    }
    if (mosaic.width > 1) hold_pixels(canvas, mosaic.width, screen);
    for (ObjectPixel& pixel : out)
        if (!pixel.color) pixel.priority = ObjectPixel{}.priority;
}

}  // namespace nue::legacy::tile2d
