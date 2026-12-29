// From layers, objects and windows to a line of the picture: the two uppermost pixels at each place, and what the effects make of them.
#include "nue_legacy/tile2d/line.hpp"
#include "effects.hpp"
#include "windows.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

// A pixel in the pile: its colour in the lower 18 bits (as its Depth has it), then whose it is, and how it wants to be blended.
constexpr uint32_t kColor = 0x3FFFF, kOwner = 18, kBlends = 1u << 21, kAlpha = 22;
constexpr uint32_t kObjects = 4, kBackdrop = 5, kNothing = 6;                       // owners after the four backgrounds

struct Pile {
    uint32_t top[kMaxWidth], below[kMaxWidth];
    uint8_t shown[kMaxWidth];
};
void put(Pile& pile, uint32_t x, uint32_t pixel, bool here) {
    pile.below[x] = here ? pile.top[x] : pile.below[x];
    pile.top[x] = here ? pixel : pile.top[x];
}

template <class Depth> void put_background(Pile& pile, const Line& line, uint32_t number, uint32_t width) {
    for (uint32_t x = 0; x < width; ++x) put(pile, x, Depth::of(line[x]) | number << kOwner, (line[x] & kOpaque) && (pile.shown[x] >> number & 1));
}

// The 3D picture as background 0. A pixel with alpha 0 is a hole.
template <class Depth> void put_line_with_alpha(Pile& pile, const Line& line, const std::array<uint8_t, kMaxWidth>& alpha, uint32_t width) {
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t a = alpha[x] & 31;
        put(pile, x, Depth::of(line[x]) | a << kAlpha, (line[x] & kOpaque) && a && (pile.shown[x] & 1));
    }
}
void put_picture(Pile& pile, const uint32_t* picture, uint32_t width) {
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t p = picture[x], a = p >> 24 & 31;
        put(pile, x, (p & 63) | (p >> 8 & 63) << 6 | (p >> 16 & 63) << 12 | a << kAlpha, a && (pile.shown[x] & 1));
    }
}

// The objects are one layer whose pixels have a priority each. `present`: the priorities that there are; `special`: some pixel blends by itself.
struct Sprites {
    uint32_t pixels[kMaxWidth];
    uint8_t priority[kMaxWidth];
    uint32_t present = 0;
    bool special = false;
};
template <class Depth> void gather(const ObjectLine& objects, const Pile& pile, uint32_t width, Sprites& sprites) {
    for (uint32_t x = 0; x < width; ++x) {
        const ObjectPixel& o = objects[x];
        sprites.pixels[x] = 0;
        sprites.priority[x] = 0xFF;
        if (!(o.color & kOpaque) || !(pile.shown[x] >> kObjects & 1)) continue;
        sprites.pixels[x] = Depth::of(o.color) | kObjects << kOwner | (o.blended ? kBlends : 0) | uint32_t(o.alpha & 31) << kAlpha;
        sprites.priority[x] = o.priority & 3;
        sprites.present |= 1u << (o.priority & 3);
        sprites.special |= o.blended || o.alpha;
    }
}

// What the effects make of a pixel and the one under it. Pixels that blend by themselves do so whatever the effect is, and where a window forbids effects as well; when
// what lies under them is no second target they are pixels like the others.
template <class Depth> uint32_t finish(const Composition& c, uint32_t eva, uint32_t evb, uint32_t evy, uint32_t top, uint32_t below, uint8_t shown) {
    const uint32_t color = top & kColor, owner = top >> kOwner & 7, alpha = top >> kAlpha & 31;
    const bool second = (c.second & 0x3F) >> (below >> kOwner & 7) & 1;
    if (second && (alpha || (top & kBlends))) {
        if (owner == 0) return blend_picture<Depth>(color, below & kColor, alpha);
        return alpha ? blend<Depth>(color, below & kColor, alpha, 16 - std::min(alpha, 16u)) : blend<Depth>(color, below & kColor, eva, evb);
    }
    if (!(shown >> 5 & 1) || !(c.first >> owner & 1)) return color;
    switch (c.effect & 3) {
        case 1: return second ? blend<Depth>(color, below & kColor, eva, evb) : color;
        case 2: return brighter<Depth>(color, evy);
        case 3: return darker<Depth>(color, evy);
        default: return color;
    }
}

template <class Depth, class Out> void put_together(const Composition& c, const uint32_t* picture, uint32_t y, uint32_t width, Out&& out) {
    width = std::min(width, kMaxWidth);
    Pile pile;
    show_windows(c, y, width, pile.shown);
    std::fill_n(pile.top, width, Depth::of(c.backdrop) | kBackdrop << kOwner);
    std::fill_n(pile.below, width, kNothing << kOwner);                             // nothing lies under the backdrop: it is never blended with itself
    Sprites sprites;
    if (c.objects) gather<Depth>(*c.objects, pile, width, sprites);

    // From the back to the front: priority 3 first, in each the objects last and the backgrounds before them from the highest number down.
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
        for (uint32_t x = 0; x < width; ++x) out(x, pile.top[x] & kColor);
        return;
    }
    const uint32_t eva = std::min(c.eva, 16u), evb = std::min(c.evb, 16u), evy = std::min(c.evy, 16u);
    for (uint32_t x = 0; x < width; ++x) out(x, finish<Depth>(c, eva, evb, evy, pile.top[x], pile.below[x], pile.shown[x]));
}

}  // namespace

void compose(const Composition& c, uint32_t y, uint32_t width, uint16_t* out) {
    put_together<AdvanceDepth>(c, nullptr, y, width, [out](uint32_t x, uint32_t color) { out[x] = uint16_t(color); });
}

void compose_wide(const Composition& c, const uint32_t* picture, uint32_t y, uint32_t width, uint32_t* out) {
    put_together<WideDepth>(c, picture, y, width, [out](uint32_t x, uint32_t color) { out[x] = (color & 63) | (color >> 6 & 63) << 8 | (color >> 12 & 63) << 16; });
}

}  // namespace nue::legacy::tile2d
