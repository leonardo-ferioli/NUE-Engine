// The 2D engine once more, pixel by pixel and with nothing in mind but being right: each function says what one pixel is, from the description of the hardware. The random
// tests hold the engine against it. It shares no code with the engine.
#pragma once
#include "nue_legacy/tile2d/line.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace slow {
using namespace nue::legacy::tile2d;

inline int64_t floor_div(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
inline int64_t floor_mod(int64_t a, int64_t b) { return a - floor_div(a, b) * b; }

inline uint32_t mosaic_row(const Mosaic& m, uint32_t y) { return m.row >= 0 ? uint32_t(m.row) : y % m.height; }

// The number of a pixel in a tile of 8 x 8.
inline uint32_t tile_pixel(const View& memory, uint32_t address, bool colors256, uint32_t x, uint32_t y) {
    if (colors256) return memory.byte(address + y * 8 + x);
    const uint32_t pair = memory.byte(address + y * 4 + x / 2);
    return x % 2 ? pair / 16 : pair % 16;
}

inline uint16_t text(const TextLayer& l, const View& memory, const Palette& palette, const Mosaic& m, uint32_t x, uint32_t y) {
    if (l.mosaic) {
        x -= x % m.width;
        y -= mosaic_row(m, y);
    }
    const uint32_t px = uint32_t(floor_mod(int64_t(x) + l.x, l.width)), py = uint32_t(floor_mod(int64_t(y) + int64_t(l.y), l.height));
    const uint32_t block = px / 256 + py / 256 * (l.width == 512 ? 2 : 1);
    const uint32_t entry = memory.half(l.map + block * 2048 + (py % 256 / 8 * 32 + px % 256 / 8) * 2);
    const uint32_t tx = entry & 0x400 ? 7 - px % 8 : px % 8, ty = entry & 0x800 ? 7 - py % 8 : py % 8;
    const uint32_t number = tile_pixel(memory, l.tiles + entry % 1024 * (l.colors256 ? 64 : 32), l.colors256, tx, ty);
    if (!number) return 0;
    if (!l.colors256) return palette.standard[entry / 4096 * 16 + number] | kOpaque;
    return (palette.extended ? palette.extended[entry / 4096 * 256 + number] : palette.standard[number]) | kOpaque;
}

inline uint16_t affine(const AffineLayer& l, const View& memory, const Palette& palette, const Mosaic& m, uint32_t x) {
    if (l.mosaic) x -= x % m.width;
    int64_t px = floor_div(int64_t(l.x) + int64_t(l.dx) * x, 256), py = floor_div(int64_t(l.y) + int64_t(l.dy) * x, 256);
    if (l.wrap) {
        px = floor_mod(px, l.width);
        py = floor_mod(py, l.height);
    }
    if (px < 0 || py < 0 || px >= l.width || py >= l.height) return 0;
    const uint32_t ux = uint32_t(px), uy = uint32_t(py), place = uy / 8 * (l.width / 8) + ux / 8;
    uint32_t number = 0;
    const uint16_t* colors = palette.standard;
    switch (l.surface) {
        case Surface::Tiles8: number = tile_pixel(memory, l.tiles + memory.byte(l.map + place) * 64u, true, ux % 8, uy % 8); break;
        case Surface::Tiles16: {
            const uint32_t entry = memory.half(l.map + place * 2);
            number = tile_pixel(memory, l.tiles + entry % 1024 * 64, true, entry & 0x400 ? 7 - ux % 8 : ux % 8, entry & 0x800 ? 7 - uy % 8 : uy % 8);
            if (palette.extended) colors = palette.extended + entry / 4096 * 256;
            break;
        }
        case Surface::Bitmap8: number = memory.byte(l.tiles + uy * l.width + ux); break;
        case Surface::Bitmap15: {
            const uint16_t color = memory.half(l.tiles + (uy * l.width + ux) * 2);
            return l.alpha_bit && !(color & 0x8000) ? uint16_t(0) : uint16_t(color | kOpaque);
        }
    }
    return number ? uint16_t(colors[number] | kOpaque) : uint16_t(0);
}

// ---- objects
struct Entry {
    uint32_t first, second, third;
    int x, y, width, height, area_width, area_height;
    bool turned, hidden;
    uint32_t mode;
};
inline Entry entry(const uint8_t* attributes, uint32_t n) {
    static const int sizes[4][4][2] = {{{8, 8}, {16, 16}, {32, 32}, {64, 64}},
                                       {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
                                       {{8, 16}, {8, 32}, {16, 32}, {32, 64}},
                                       {{8, 8}, {8, 8}, {8, 8}, {8, 8}}};
    const auto half = [&](uint32_t at) { return uint32_t(attributes[at]) + 256u * attributes[at + 1]; };
    Entry e{};
    e.first = half(n * 8);
    e.second = half(n * 8 + 2);
    e.third = half(n * 8 + 4);
    e.turned = e.first & 0x100;
    e.hidden = !e.turned && (e.first & 0x200);
    e.mode = e.first / 1024 % 4;
    e.x = int(e.second % 512);
    if (e.x > 255) e.x -= 512;
    e.y = int(e.first % 256);
    e.width = sizes[e.first >> 14][e.second >> 14][0];
    e.height = sizes[e.first >> 14][e.second >> 14][1];
    const int times = e.turned && (e.first & 0x200) ? 2 : 1;
    e.area_width = e.width * times;
    e.area_height = e.height * times;
    return e;
}
// The row of the object's area that line y shows, or -1.
inline int row(const Entry& e, const ObjectRules& rules, int y) {
    if (e.hidden || (e.mode == 3 && !rules.bitmaps)) return -1;
    if (e.x >= int(rules.screen_width) || e.x + e.area_width <= 0) return -1;
    if (rules.top_only) {
        if (e.y + e.area_height < 256) return y >= e.y && y < e.y + e.area_height ? y - e.y : -1;
        const int top = e.y - 256;                                                  // it begins above the screen
        return y < top + e.area_height && y < e.y ? y - top : -1;
    }
    if (y >= e.y && y < e.y + e.area_height) return y - e.y;
    return y < e.y - 256 + e.area_height ? y - e.y + 256 : -1;
}
// The colour of a place in the object's picture, with kOpaque, or 0.
inline uint16_t object_pixel(const Entry& e, const View& memory, const Palette& palette, const ObjectRules& rules, uint32_t x, uint32_t y) {
    const uint32_t tile = e.third % 1024, bank = e.third / 4096, width = uint32_t(e.width);
    if (e.mode == 3) {
        uint32_t at;
        if (rules.bitmap_unit) at = tile * rules.bitmap_unit + (y * width + x) * 2;
        else {
            const uint32_t in_row = rules.bitmap_sheet / 8;
            at = ((tile / in_row * 8 + y) * rules.bitmap_sheet + tile % in_row * 8 + x) * 2;
        }
        const uint16_t color = memory.half(at);
        return color & 0x8000 ? color : uint16_t(0);
    }
    const bool colors256 = e.first & 0x2000;
    const uint32_t across = x / 8, down = y / 8;
    uint32_t address;
    if (!rules.two_dimensional) address = tile * rules.tile_unit + (down * (width / 8) + across) * (colors256 ? 64 : 32);
    else if (!rules.strict_sheet) address = (tile + down * 32 + across * (colors256 ? 2 : 1)) * 32;
    else {
        const uint32_t sheet_row = (tile / 32 + down) % 32;
        const uint32_t column = colors256 ? (tile % 32 / 2 * 2 + across * 2) % 32 : (tile % 32 + across) % 32;
        address = (sheet_row * 32 + column) * 32;
    }
    const uint32_t line = address + y % 8 * (colors256 ? 8 : 4);
    if (rules.first_tile && line % 0x8000 / 32 < rules.first_tile) return 0;
    const uint32_t number = tile_pixel(memory, address, colors256, x % 8, y % 8);
    if (!number) return 0;
    if (!colors256) return palette.standard[bank * 16 + number] | kOpaque;
    return (palette.extended ? palette.extended[bank * 256 + number] : palette.standard[number]) | kOpaque;
}

struct Place { ObjectPixel pixel; bool mosaic = false; };                           // `pixel.priority` also for holes here
inline void objects(const uint8_t* attributes, const View& memory, const Palette& palette, const ObjectRules& rules, const Mosaic& m, uint32_t y, ObjectLine& out) {
    std::vector<Place> places(256);
    int time = rules.cycles ? int(rules.cycles) : 1 << 30;                          // what is left of it
    for (uint32_t n = 0; n < 128 && time > 0; ++n) {
        const Entry e = entry(attributes, n);
        const int line_row = row(e, rules, int(y));
        if (line_row < 0) {
            time -= 2;
            continue;
        }
        const bool mosaic = (e.first & 0x1000) && e.mode != 2;
        const int area_row = mosaic ? std::max(0, line_row - int(mosaic_row(m, y))) : line_row;
        const auto number = [&](uint32_t at) { return int(int16_t(attributes[at] + 256 * attributes[at + 1])); };
        const uint32_t matrix = e.second / 512 % 32 * 32;
        if (e.turned) time -= 10;
        for (int column = 0; column < e.area_width; ++column) {
            const int x = e.x + column;
            // Left of the screen no time goes by; of an object that is not turned the console takes two pixels at once.
            if (e.turned ? x < 0 : x < -1 || (x == -1 && e.x % 2 == 0)) continue;
            time -= e.turned ? 2 : 1;
            if (time < 0 || x < 0 || x >= int(rules.screen_width)) continue;
            int px = column, py = area_row;
            if (e.turned) {
                const int right = column - e.area_width / 2, below = area_row - e.area_height / 2;
                px = int(floor_div(number(matrix + 6) * right + number(matrix + 14) * below, 256)) + e.width / 2;
                py = int(floor_div(number(matrix + 22) * right + number(matrix + 30) * below, 256)) + e.height / 2;
                if (px < 0 || py < 0 || px >= e.width || py >= e.height) continue;
            } else {
                if (e.second & 0x1000) px = e.width - 1 - px;
                if (e.second & 0x2000) py = e.height - 1 - py;
            }
            const uint32_t bank = e.third / 4096;
            if (e.mode == 3 && !bank) continue;
            const uint16_t color = object_pixel(e, memory, palette, rules, uint32_t(px), uint32_t(py));
            Place& p = places[size_t(x)];
            const uint8_t priority = e.third / 1024 % 4;
            if (e.mode == 2 && color) {
                p.pixel.window = true;
                continue;
            }
            if (e.mode == 2 && rules.order_by_priority) continue;
            const bool drawn = p.pixel.color != 0, in_front = !drawn || priority < p.pixel.priority;
            if (!in_front) continue;
            if (!color && drawn && rules.order_by_priority) continue;
            if (color) {
                p.pixel.color = color;
                p.pixel.blended = e.mode == 1;
                p.pixel.alpha = uint8_t(e.mode == 3 ? bank + 1 : 0);
            }
            p.pixel.priority = priority;
            p.mosaic = mosaic;
        }
    }
    Place held;
    for (uint32_t x = 0; x < 256; ++x) {
        const Place& p = places[x];
        if (x % m.width == 0 || !p.mosaic || !held.mosaic || p.pixel.priority < held.pixel.priority) held = p;
        out[x] = held.pixel;
        out[x].window = p.pixel.window;
        if (!out[x].color) out[x].priority = 4;
    }
}

// ---- composition
// Which places a window is open at, as the console finds out: it runs through all places again and again, opens at the first edge and closes at the second.
inline std::vector<bool> open_places(uint32_t first, uint32_t second) {
    std::vector<bool> open(512);
    bool now = false;
    for (uint32_t at = 0; at < 1024; ++at) {
        if (at % 512 == first) now = true;
        if (at % 512 == second) now = false;
        open[at % 512] = now;
    }
    return open;
}

struct Seen { uint32_t owner = 6, channels[3] = {}, alpha = 0; bool blends = false; };                              // owner: 0 to 3 backgrounds, 4 objects, 5 backdrop, 6 nothing
inline Seen seen(uint32_t owner, uint16_t color, bool wide) {
    Seen s;
    s.owner = owner;
    for (uint32_t i = 0; i < 3; ++i) s.channels[i] = (color >> i * 5) % 32 * (wide || i == 1 ? 2 : 1);              // the Game Boy Advance has six bits for green alone
    return s;
}
// The two windows on one line.
struct Windows {
    Windows(const Composition& c, uint32_t y) {
        for (int i = 0; i < 2; ++i)
            if (c.windows[i].on && open_places(c.windows[i].top, c.windows[i].bottom)[y]) open[i] = open_places(c.windows[i].left, c.windows[i].right);
            else open[i].assign(512, false);
    }
    std::vector<bool> open[2];
};
// One pixel of the picture; its channels with the bits that they have inside.
inline Seen compose(const Composition& c, const Windows& windows, const uint32_t* picture, uint32_t x, bool wide) {
    uint32_t shown = 0x3F;
    if (c.windows[0].on || c.windows[1].on || c.object_window) {
        if (windows.open[0][x]) shown = c.windows[0].layers;
        else if (windows.open[1][x]) shown = c.windows[1].layers;
        else if (c.object_window && c.objects && (*c.objects)[x].window) shown = c.object_window_layers;
        else shown = c.outside_layers;
    }
    std::vector<Seen> pile;                                                         // from the front to the back
    for (uint32_t priority = 0; priority < 4; ++priority) {
        if (c.objects && (shown & 16) && (*c.objects)[x].color && (*c.objects)[x].priority == priority) {
            const ObjectPixel& o = (*c.objects)[x];
            pile.push_back(seen(4, o.color, wide));
            pile.back().alpha = o.alpha;
            pile.back().blends = o.blended || o.alpha;
        }
        for (uint32_t number = 0; number < 4; ++number) {
            if (c.priority[number] != priority || !(shown >> number & 1)) continue;
            if (number == 0 && picture) {
                if (!(picture[x] >> 24 & 31)) continue;
                Seen s;
                s.owner = 0;
                for (uint32_t i = 0; i < 3; ++i) s.channels[i] = picture[x] >> i * 8 & 63;
                s.alpha = picture[x] >> 24 & 31;
                s.blends = true;
                pile.push_back(s);
                continue;
            }
            if (!c.backgrounds[number] || !(*c.backgrounds[number])[x]) continue;
            if (number == 0 && c.alpha0 && !(*c.alpha0)[x]) continue;
            pile.push_back(seen(number, (*c.backgrounds[number])[x], wide));
            if (number == 0 && c.alpha0) {
                pile.back().alpha = (*c.alpha0)[x];
                pile.back().blends = true;
            }
        }
    }
    pile.push_back(seen(5, c.backdrop, wide));
    pile.push_back(Seen{});

    Seen s = pile[0];
    const Seen& below = pile[1];
    const bool second = below.owner < 6 && (c.second >> below.owner & 1), first = c.first >> s.owner & 1, effects = shown & 32;
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t most = wide || i == 1 ? 63 : 31, mine = s.channels[i], other = below.channels[i];
        const auto nearest = [](uint32_t sum) { return sum / 16 + (sum % 16 >= 8 ? 1 : 0); };                      // a half goes up
        const auto nearest_down = [](uint32_t sum) { return sum / 16 + (sum % 16 > 8 ? 1 : 0); };                  // a half goes down
        uint32_t v = mine;
        if (s.blends && second && s.owner == 0) v = s.alpha == 31 ? mine : (mine * (s.alpha + 1) + other * (31 - s.alpha) + 16) / 32;
        else if (s.blends && second && s.alpha) v = std::min(most, nearest(mine * s.alpha + other * (16 - s.alpha)));
        else if ((s.blends && second) || (effects && first && second && c.effect == 1)) v = std::min(most, nearest(mine * std::min(c.eva, 16u) + other * std::min(c.evb, 16u)));
        else if (effects && first && c.effect == 2) v = mine + nearest((most - mine) * std::min(c.evy, 16u));
        else if (effects && first && c.effect == 3) v = mine - nearest_down(mine * std::min(c.evy, 16u));
        s.channels[i] = v;
    }
    return s;
}
inline uint16_t narrow(const Seen& s) { return uint16_t(s.channels[0] | s.channels[1] / 2 << 5 | s.channels[2] << 10); }
inline uint32_t wide(const Seen& s) { return s.channels[0] | s.channels[1] << 8 | s.channels[2] << 16; }

}  // namespace slow
