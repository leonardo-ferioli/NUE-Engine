// Gain control, the same in both codecs. Before a loud moment a transform codec spreads noise into the silence; the encoder therefore levels the signal out before it transforms
// it, and says with up to seven points how loud each part was. The decoder puts the loudness back while it overlaps two frames.
#pragma once
#include <array>
#include <cstdint>

namespace nue::legacy::atrac {

struct GainCurve {                                      // of one band in one frame
    uint32_t points = 0;
    std::array<uint8_t, 7> level{};                     // powers of two, downwards from a level that changes nothing
    std::array<uint8_t, 7> place{};                     // where the level changes, ascending
};
struct GainRule {
    uint32_t neutral;                                   // the level that changes nothing
    uint32_t step;                                      // samples from one place to the next, and how long a change takes
};
inline constexpr GainRule kGainAtrac3{4, 8}, kGainAtrac3plus{6, 4};

// `windowed` has 2 * count samples of one band. The first half is overlapped with `tail`, the second half of the frame before, and written to `out`; the second half becomes the tail.
// `before` is the curve that came with the frame before: a curve is about the overlap that follows its frame.
void overlap(const GainRule& rule, const GainCurve& before, const GainCurve& now, const float* windowed, float* tail, float* out, uint32_t count);

}  // namespace nue::legacy::atrac
