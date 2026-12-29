#include "band_joiner.hpp"
#include <algorithm>

namespace nue::legacy::atrac::three {
namespace {
#include "tables.inc"
}  // namespace

// Sample 2 j takes the even taps over the differences up to j, sample 2 j + 1 the odd taps over the sums.
void PairJoiner::run(const float* low, const float* high, uint32_t count, float* out) {
    constexpr uint32_t kHalf = kTaps / 2;
    static const std::array<std::array<float, kHalf>, 2> taps = [] {            // backwards, so that they run along with the samples
        std::array<std::array<float, kHalf>, 2> table{};
        for (uint32_t i = 0; i < kTaps; ++i) table[i % 2][kHalf - 1 - i / 2] = 2.0f * kSplitterHalf[i < kHalf ? i : kTaps - 1 - i];
        return table;
    }();
    std::array<float, kKept + kMost> sum, difference;
    std::copy(sum_.begin(), sum_.end(), sum.begin());
    std::copy(difference_.begin(), difference_.end(), difference.begin());
    for (uint32_t i = 0; i < count; ++i) {
        sum[kKept + i] = low[i] + high[i];
        difference[kKept + i] = low[i] - high[i];
    }
    for (uint32_t j = 0; j < count; ++j) {
        float even = 0, odd = 0;
        for (uint32_t i = 0; i < kHalf; ++i) {
            even += difference[j + i] * taps[0][i];
            odd += sum[j + i] * taps[1][i];
        }
        out[2 * j] = even;
        out[2 * j + 1] = odd;
    }
    std::copy_n(sum.begin() + count, kKept, sum_.begin());
    std::copy_n(difference.begin() + count, kKept, difference_.begin());
}

void BandJoiner::run(const float* bands, float* out) {
    std::array<float, kLines / 2> low, high;
    low_.run(bands, bands + kBandLines, kBandLines, low.data());
    high_.run(bands + 3 * kBandLines, bands + 2 * kBandLines, kBandLines, high.data());      // the upper half came out of the first split upside down
    all_.run(low.data(), high.data(), kLines / 2, out);
}

}  // namespace nue::legacy::atrac::three
