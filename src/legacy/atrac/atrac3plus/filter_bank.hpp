// The two stages that turn lines into sound: each band's own transform with its window, and the filter that joins the 16 bands.
#pragma once
#include "block.hpp"
#include <array>
#include <cstdint>

namespace nue::legacy::atrac::plus {

// kBandLines lines of one band -> 2 kBandLines windowed samples, still to be overlapped. A window has two shapes on each side: a sine over the whole length, or a steep one that
// is a sine over the middle half. `steep_in` is the flag of the frame before, `steep_out` this frame's.
void band_to_time(const float* lines, bool odd_band, bool steep_in, bool steep_out, float* out);

// 16 bands of kBandLines samples (one band after another) -> 2048 samples. All bands are one low-pass filter of 384 taps moved to their frequency, so one cosine transform of 16
// numbers and one pass over the taps serve them together.
class BandJoiner {
public:
    void run(const float* bands, float* out);
    void reset() { *this = {}; }

private:
    static constexpr uint32_t kSlots = 24, kKept = kSlots - 1;                  // 384 taps are 24 samples of each band
    using Slot = std::array<float, kBands>;
    std::array<Slot, kKept> even_{}, odd_{};                                    // the transforms of the last samples, unfolded for the two kinds of taps
};

}  // namespace nue::legacy::atrac::plus
