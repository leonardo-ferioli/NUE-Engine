// From layers, objects and windows to a line of the picture: the two uppermost pixels at each place, and what the effects make of them.
#include "nue_legacy/tile2d/line.hpp"
#include "effects.hpp"
#include "windows.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

// A pixel in the pile: its colour in the lower 18 bits (effects.hpp), then whose it is, and how it wants to be blended.
constexpr uint32_t kColor = 0x3FFFF, kOwner = 18, kBlends = 1u << 21, kAlpha = 22;
constexpr uint32_t kObjects = 4, kBackdrop = 5, kNothing = 6;                       // owners after the four backgrounds

struct Pile {
    uint32_t top[kMaxWidth], below[kMaxWidth];
    uint8_t shown[kMaxWidth];
};
// `here` is 0 or 1. A choice by masks and not by a branch: the compiler makes vectors of the loops around it.
void put(Pile& pile, uint32_t x, uint32_t pixel, uint32_t here) {
    const uint32_t mask = 0u - here, top = pile.top[x];
    pile.below[x] = (top & mask) | (pile.below[x] & ~mask);
    pile.top[x] = (pixel & mask) | (top & ~mask);
}

template <class Depth> void put_background(Pile& pile, const Line& line, uint32_t number, uint32_t width) {
    for (uint32_t x = 0; x < width; ++x) put(pile, x, Depth::of(line[x]) | number << kOwner, uint32_t(line[x]) >> 15 & uint32_t(pile.shown[x]) >> number);
}

// The 3D picture as background 0. A pixel with alpha 0 is a hole.
template <class Depth> void put_line_with_alpha(Pile& pile, const Line& line, const std::array<uint8_t, kMaxWidth>& alpha, uint32_t width) {
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t a = alpha[x] & 31;
        put(pile, x, Depth::of(line[x]) | a << kAlpha, uint32_t(line[x]) >> 15 & uint32_t(a != 0) & pile.shown[x]);
    }
}
void put_picture(Pile& pile, const uint32_t* picture, uint32_t width) {
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t p = picture[x], a = p >> 24 & 31;
        put(pile, x, (p & 0x3F) | (p >> 2 & 0xFC0) | (p >> 4 & 0x3F000) | a << kAlpha, uint32_t(a != 0) & pile.shown[x]);
    }
}

// The objects are one layer whose pixels have a priority each; 4: none here. `present`: the priorities that there are. `special`: some pixel blends by itself.
struct Sprites {
    uint32_t pixels[kMaxWidth];
    uint8_t priority[kMaxWidth];
    uint32_t present = 0;
    bool special = false;
};
template <class Depth> void gather(const ObjectLine& objects, const Pile& pile, uint32_t width, Sprites& sprites) {
    uint32_t special = 0;
    for (uint32_t x = 0; x < width; ++x) {
        const ObjectPixel& o = objects[x];
        const uint32_t here = uint32_t(o.color) >> 15 & uint32_t(pile.shown[x]) >> kObjects, mask = 0u - here, priority = (o.priority & 3u & mask) | (4u & ~mask);
        const uint32_t manner = uint32_t(o.blended) << 21 | (o.alpha & 31u) << kAlpha;
        sprites.pixels[x] = Depth::of(o.color) | kObjects << kOwner | manner;
        sprites.priority[x] = uint8_t(priority);
        sprites.present |= 1u << priority;
        special |= manner & mask;
    }
    sprites.special = special != 0;
}

template <class Depth, class Out> void put_together(const Composition& c, const uint32_t* picture, uint32_t y, uint32_t width, Out* out) {
    width = std::min(width, kMaxWidth);
    Pile pile;
    show_windows(c, y, width, pile.shown);
    std::fill_n(pile.top, width, Depth::of(c.backdrop) | kBackdrop << kOwner);
    std::fill_n(pile.below, width, kNothing << kOwner);                             // nothing lies under the backdrop: it is never blended with itself
    Sprites sprites;
    if (c.objects) gather<Depth>(*c.objects, pile, width, sprites);

    // From the back to the front: priority 3 first, in each the backgrounds from the highest number down, and then the objects.
    for (uint32_t priority = 4; priority-- > 0;) {
        for (uint32_t number = 4; number-- > 0;) {
            if ((c.priority[number] & 3) != priority) continue;
            if (number == 0 && picture) put_picture(pile, picture, width);
            else if (!c.backgrounds[number]) continue;
            else if (number == 0 && c.alpha0) put_line_with_alpha<Depth>(pile, *c.backgrounds[0], *c.alpha0, width);
            else put_background<Depth>(pile, *c.backgrounds[number], number, width);
        }
        if (sprites.present >> priority & 1)
            for (uint32_t x = 0; x < width; ++x) put(pile, x, sprites.pixels[x], sprites.priority[x] == priority);
    }

    if (!(c.effect & 3) && !sprites.special && !picture && !c.alpha0) {
        for (uint32_t x = 0; x < width; ++x) out[x] = Depth::close(pile.top[x]);
        return;
    }
    const EffectTables tables(c);
    const uint32_t targets = c.second & 0x3Fu;
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t top = pile.top[x], below = pile.below[x], owner = top >> kOwner & 7, alpha = top >> kAlpha & 31;
        const uint32_t second = targets >> (below >> kOwner & 7) & 1;
        const Weights plain = tables.plain[(top >> kOwner & 15) | second << 4 | (pile.shown[x] >> 5 & 1u) << 5];
        const Weights own = EffectTables::kOwnAlpha[alpha | uint32_t(owner == 0) << 5];
        out[x] = Depth::close(weigh<Depth>(top & kColor, below & kColor, second && alpha ? own : plain));
    }
}

}  // namespace

void compose(const Composition& c, uint32_t y, uint32_t width, uint16_t* out) { put_together<AdvanceDepth>(c, nullptr, y, width, out); }

void compose_wide(const Composition& c, const uint32_t* picture, uint32_t y, uint32_t width, uint32_t* out) { put_together<WideDepth>(c, picture, y, width, out); }

}  // namespace nue::legacy::tile2d
