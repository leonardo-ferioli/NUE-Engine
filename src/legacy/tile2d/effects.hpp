// The arithmetic of the two picture units: blending and brightness, in the bits that each has for a channel. Both round, and the sums were found on the consoles
// themselves by others (docs/THIRD_PARTY_ARM.md); the usual formulas of the documentation cut the rest off and come out one lower now and then.
//
// While a line is put together a colour is 18 bits, six for each channel, red the lowest.
#pragma once
#include "nue_legacy/tile2d/line.hpp"

#include <array>
#include <cstdint>

namespace nue::legacy::tile2d {

// The three channels in one word with 20 bits for each, so that one multiplication serves all.
inline constexpr uint64_t kChannels = 1 | 1ull << 20 | 1ull << 40;
constexpr uint64_t spread_channels(uint64_t color) { return (color & 0x3F) | (color & 0xFC0) << 14 | (color & 0x3F000) << 28; }
constexpr uint32_t join_channels(uint64_t c) { return uint32_t((c & 0x3F) | (c >> 14 & 0xFC0) | (c >> 28 & 0x3F000)); }

// The Game Boy Advance: five bits for red and blue, six for green. The sixth is bit 15 of a palette entry, which a Line has no place for: it counts as 0 here.
struct AdvanceDepth {
    static constexpr uint64_t kMost = 31 | 63ull << 20 | 31ull << 40;
    static uint32_t of(uint32_t color) { return (color & 0x1F) | (color & 0x3E0) << 2 | (color & 0x7C00) << 2; }
    static uint16_t close(uint32_t c) { return uint16_t((c & 0x1F) | (c >> 2 & 0x3E0) | (c >> 2 & 0x7C00)); }
};
// The Nintendo DS: six bits for each.
struct WideDepth {
    static constexpr uint64_t kMost = kChannels * 63;
    static uint32_t of(uint32_t color) { return (color & 0x1F) << 1 | (color & 0x3E0) << 2 | (color & 0x7C00) << 3; }
    static uint32_t close(uint32_t c) { return (c & 0x3F) | (c & 0xFC0) << 2 | (c & 0x3F000) << 4; }
};

// Every effect is a sum of three parts, in 32nds: the pixel, what lies under it, and the most that a channel can be. To the nearest, a half upwards. Darkness is what is left
// of the pixel; that the consoles take away less when it is a half comes to the same.
struct Weights { uint8_t own = 32, below = 0, most = 0; };

// What the registers say, once for a line, so that a pixel only has to look it up.
struct EffectTables {
    explicit EffectTables(const Composition& c);

    // By owner (3 bits), whether the pixel wants to be blended anyway, whether a second target lies under it, and whether the window allows effects.
    std::array<Weights, 64> plain;
    // By alpha (5 bits), whether the pixel is of the 3D picture. For pixels that bring a number of their own, over a second target.
    static const std::array<Weights, 64> kOwnAlpha;
};

template <class Depth> uint32_t weigh(uint32_t own, uint32_t below, Weights w) {
    const uint64_t sum = spread_channels(own) * w.own + spread_channels(below) * w.below + Depth::kMost * w.most + kChannels * 16;
    const uint64_t channels = sum >> 5 & kChannels * 0xFF;                          // at most 126
    const uint64_t over = ((channels + kChannels * 0xFF - Depth::kMost) >> 8 & kChannels) * 0xFF;                   // where that is more than there is
    return join_channels((channels & ~over) | (Depth::kMost & over));
}

}  // namespace nue::legacy::tile2d
