// The arithmetic of the two picture units: blending and brightness, in the bits that each has for a channel. Both round, and the sums were found on the consoles
// themselves by others (docs/THIRD_PARTY_ARM.md); the usual formulas of the documentation cut the rest off and come out one lower now and then.
#pragma once
#include "nue_legacy/tile2d/line.hpp"

#include <algorithm>
#include <cstdint>

namespace nue::legacy::tile2d {

struct Channels { uint32_t red, green, blue; };

// The Game Boy Advance: five bits for red and blue, six for green. The sixth is bit 15 of a palette entry, which a Line has no place for: it counts as 0 here.
struct AdvanceDepth {
    static constexpr Channels kMost{31, 63, 31};
    static uint32_t of(uint32_t color) { return color & 0x7FFF; }
    static Channels open(uint32_t c) { return {c & 31, (c >> 5 & 31) * 2, c >> 10 & 31}; }
    static uint32_t close(const Channels& c) { return c.red | c.green >> 1 << 5 | c.blue << 10; }
};
// The Nintendo DS: six bits for each, side by side while a line is put together.
struct WideDepth {
    static constexpr Channels kMost{63, 63, 63};
    static uint32_t of(uint32_t color) { return (color & 0x1F) << 1 | (color & 0x3E0) << 2 | (color & 0x7C00) << 3; }
    static Channels open(uint32_t c) { return {c & 63, c >> 6 & 63, c >> 12 & 63}; }
    static uint32_t close(const Channels& c) { return c.red | c.green << 6 | c.blue << 12; }
};

template <class Depth, class Each> uint32_t for_channels(uint32_t a, uint32_t b, Each&& each) {
    const Channels x = Depth::open(a), y = Depth::open(b);
    return Depth::close({each(x.red, y.red, Depth::kMost.red), each(x.green, y.green, Depth::kMost.green), each(x.blue, y.blue, Depth::kMost.blue)});
}

// Sixteenths of both.
template <class Depth> uint32_t blend(uint32_t a, uint32_t b, uint32_t of_a, uint32_t of_b) {
    return for_channels<Depth>(a, b, [=](uint32_t x, uint32_t y, uint32_t most) { return std::min((x * of_a + y * of_b + 8) >> 4, most); });
}
// The 3D picture over something else: alpha 0 to 31.
template <class Depth> uint32_t blend_picture(uint32_t a, uint32_t b, uint32_t alpha) {
    return for_channels<Depth>(a, b, [=](uint32_t x, uint32_t y, uint32_t) { return alpha == 31 ? x : (x * (alpha + 1) + y * (31 - alpha) + 16) >> 5; });
}
template <class Depth> uint32_t brighter(uint32_t a, uint32_t much) {
    return for_channels<Depth>(a, 0, [=](uint32_t x, uint32_t, uint32_t most) { return x + (((most - x) * much + 8) >> 4); });
}
template <class Depth> uint32_t darker(uint32_t a, uint32_t much) {
    return for_channels<Depth>(a, 0, [=](uint32_t x, uint32_t, uint32_t) { return x - ((x * much + 7) >> 4); });
}

}  // namespace nue::legacy::tile2d
