// From layers, objects and windows to a line of the picture: the two uppermost pixels at each place, and what the effects make of them.
#include "nue_legacy/tile2d/line.hpp"
#include "effects.hpp"
#include "windows.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

// A pixel is one word, and the word with the lowest number lies uppermost: its rank in the highest five bits, then how it wants to be blended, whose it is, and its colour
// (effects.hpp). A hole is the highest number of all.
constexpr uint32_t kColor = 0x3FFFF, kOwner = 18, kBlends = 1u << 21, kAlpha = 22, kRank = 27;
constexpr uint32_t kObjects = 4, kBackdrop = 5, kNothing = 6;                       // owners after the four backgrounds
// In each priority the objects come first, then the backgrounds by their numbers. Behind all of them the backdrop, and behind that nothing.
constexpr uint32_t rank_of_objects(uint32_t priority) { return priority * 5 << kRank; }
constexpr uint32_t rank_of_background(uint32_t priority, uint32_t number) { return (priority * 5 + 1 + number) << kRank; }
constexpr uint32_t kLastRanks = 20;

// `here` is 0 or 1.
uint32_t or_hole(uint32_t pixel, uint32_t here) { return pixel | (here - 1); }

// The two uppermost pixels of each place. Each layer goes over the whole line without a branch, so that the compiler makes vectors of it.
struct Pile {
    uint32_t top[kMaxWidth];
    uint32_t below[kMaxWidth];
};
void put(Pile& pile, const uint32_t* layer, uint32_t width) {
    uint32_t* __restrict top = pile.top;
    uint32_t* __restrict below = pile.below;
    const uint32_t* __restrict pixels = layer;
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t behind = std::max(top[x], pixels[x]);
        top[x] = std::min(top[x], pixels[x]);
        below[x] = std::min(below[x], behind);
    }
}

template <class Depth> void read_background(const Line& line, const uint8_t* __restrict shown, uint32_t number, uint32_t manner, uint32_t width, uint32_t* __restrict pixels) {
    for (uint32_t x = 0; x < width; ++x) pixels[x] = or_hole(Depth::of(line[x]) | manner, uint32_t(line[x]) >> 15 & uint32_t(shown[x]) >> number);
}

// The 3D picture is background 0, with an alpha for each pixel; alpha 0 is a hole.
template <class Depth>
void read_line_with_alpha(const Line& line, const uint8_t* __restrict alpha, const uint8_t* __restrict shown, uint32_t manner, uint32_t width, uint32_t* __restrict pixels) {
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t a = alpha[x] & 31u;
        pixels[x] = or_hole(Depth::of(line[x]) | a << kAlpha | manner, uint32_t(line[x]) >> 15 & uint32_t(a != 0) & shown[x]);
    }
}
void read_picture(const uint32_t* __restrict picture, const uint8_t* __restrict shown, uint32_t manner, uint32_t width, uint32_t* __restrict pixels) {
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t p = picture[x], a = p >> 24 & 31;
        pixels[x] = or_hole((p & 0x3F) | (p >> 2 & 0xFC0) | (p >> 4 & 0x3F000) | a << kAlpha | manner, uint32_t(a != 0) & shown[x]);
    }
}

// true: some pixel blends by itself.
template <class Depth> bool read_objects(const ObjectLine& objects, const uint8_t* __restrict shown, uint32_t width, uint32_t* __restrict pixels) {
    uint32_t special = 0;
    for (uint32_t x = 0; x < width; ++x) {
        const ObjectPixel& o = objects[x];
        const uint32_t manner = uint32_t(o.blended) * kBlends | (o.alpha & 31u) << kAlpha;
        special |= manner;
        pixels[x] = or_hole(Depth::of(o.color) | kObjects << kOwner | manner | rank_of_objects(o.priority & 3u), uint32_t(o.color) >> 15 & uint32_t(shown[x]) >> kObjects);
    }
    return special != 0;
}

template <class Depth, class Out> void put_together(const Composition& c, const uint32_t* picture, uint32_t y, uint32_t width, Out* out) {
    width = std::min(width, kMaxWidth);
    uint8_t shown[kMaxWidth];
    show_windows(c, y, width, shown);
    Pile pile;
    std::fill_n(pile.top, width, Depth::of(c.backdrop) | kBackdrop << kOwner | kLastRanks << kRank);
    std::fill_n(pile.below, width, kNothing << kOwner | (kLastRanks + 1) << kRank);                                 // the backdrop is never blended with itself
    uint32_t pixels[kMaxWidth];
    bool special = false;
    if (c.objects) {
        special = read_objects<Depth>(*c.objects, shown, width, pixels);
        put(pile, pixels, width);
    }
    for (uint32_t number = 0; number < 4; ++number) {
        const uint32_t manner = number << kOwner | rank_of_background(c.priority[number] & 3u, number);
        if (number == 0 && picture) read_picture(picture, shown, manner, width, pixels);
        else if (!c.backgrounds[number]) continue;
        else if (number == 0 && c.alpha0) read_line_with_alpha<Depth>(*c.backgrounds[0], c.alpha0->data(), shown, manner, width, pixels);
        else read_background<Depth>(*c.backgrounds[number], shown, number, manner, width, pixels);
        put(pile, pixels, width);
    }

    if (!(c.effect & 3) && !special && !picture && !c.alpha0) {
        for (uint32_t x = 0; x < width; ++x) out[x] = Depth::close(pile.top[x] & kColor);
        return;
    }
    const EffectTables tables(c);
    const uint32_t targets = c.second & 0x3Fu;
    for (uint32_t x = 0; x < width; ++x) {
        const uint32_t top = pile.top[x], below = pile.below[x], owner = top >> kOwner & 7, alpha = top >> kAlpha & 31;
        const uint32_t second = targets >> (below >> kOwner & 7) & 1;
        const Weights* plain = &tables.plain[(top >> kOwner & 15) | second << 4 | (shown[x] >> 5 & 1u) << 5];
        const Weights* own = &EffectTables::kOwnAlpha[alpha | uint32_t(owner == 0) << 5];
        out[x] = Depth::close(weigh<Depth>(top & kColor, below & kColor, second & uint32_t(alpha != 0) ? *own : *plain));
    }
}

}  // namespace

void compose(const Composition& c, uint32_t y, uint32_t width, uint16_t* out) { put_together<AdvanceDepth>(c, nullptr, y, width, out); }

void compose_wide(const Composition& c, const uint32_t* picture, uint32_t y, uint32_t width, uint32_t* out) { put_together<WideDepth>(c, picture, y, width, out); }

}  // namespace nue::legacy::tile2d
