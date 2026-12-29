// Joins the four bands of ATRAC3, two and two: quadrature mirror filters of 48 taps.
#pragma once
#include "sound_unit.hpp"
#include <array>
#include <cstdint>

namespace nue::legacy::atrac::three {

class PairJoiner {                                      // two bands of `count` samples -> one of 2 count
public:
    static constexpr uint32_t kTaps = 48, kMost = kLines / 2;
    void run(const float* low, const float* high, uint32_t count, float* out);  // `out` may be where the bands are

private:
    static constexpr uint32_t kKept = kTaps / 2 - 1;
    std::array<float, kKept> sum_{}, difference_{};     // of the last samples of both
};

class BandJoiner {
public:
    void run(const float* bands, float* out);           // four bands of 256 samples, one after another -> 1024 samples
    void reset() { *this = {}; }

private:
    PairJoiner low_, high_, all_;
};

}  // namespace nue::legacy::atrac::three
