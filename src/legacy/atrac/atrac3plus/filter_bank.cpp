#include "filter_bank.hpp"
#include "../common/transform.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace nue::legacy::atrac::plus {
namespace {
#include "prototype.inc"

using Window = std::array<float, kBandLines>;
Window make_window(bool steep) {
    Window out{};
    const uint32_t flat = steep ? kBandLines / 4 : 0, rise = kBandLines - 2 * flat;
    for (uint32_t i = 0; i < kBandLines; ++i) {
        if (i < flat) out[i] = 0.0f;
        else if (i >= flat + rise) out[i] = 1.0f;
        else out[i] = static_cast<float>(std::sin((i - flat + 0.5) * std::numbers::pi / (2.0 * rise)));
    }
    return out;
}
const Window& window(bool steep) {
    static const Window sine = make_window(false), short_sine = make_window(true);
    return steep ? short_sine : sine;
}

// The taps with the signs that the bands' cosines take on over a period of 64, and with the scale of the output.
using Taps = std::array<std::array<float, kBands>, 24>;
Taps make_taps() {
    Taps out{};
    for (uint32_t i = 0; i < 384; ++i) {
        const float tap = kPrototypeHalf[i < 192 ? i : 383 - i] / 1024.0f;
        out[i / 16][i % 16] = (i / 32) % 2 != 0 ? -tap : tap;
    }
    return out;
}
}  // namespace

void band_to_time(const float* lines, bool odd_band, bool steep_in, bool steep_out, float* out) {
    std::array<float, kBandLines> turned;
    if (odd_band) {                                                             // the split into bands turns every other one upside down
        std::reverse_copy(lines, lines + kBandLines, turned.begin());
        lines = turned.data();
    }
    CosineTransform::of(kBandLines).inverse_mdct(lines, out);
    const Window &in = window(steep_in), &away = window(steep_out);
    for (uint32_t i = 0; i < kBandLines; ++i) {
        out[i] *= in[i];
        out[kBandLines + i] *= away[kBandLines - 1 - i];
    }
}

// Sample 16 s + i is the sum over the slots d of the band samples s - d with taps 16 d + i, where band b's tap n is the prototype's times cos(pi / 32 (2 b + 1)(n - 7.5)). Summed over
// the bands first, that cosine sum depends on n only modulo 64 and with symmetries: 16 numbers, a transform of type IV, stand for all of it.
void BandJoiner::run(const float* bands, float* out) {
    static const Taps taps = make_taps();
    const CosineTransform& transform = CosineTransform::of(kBands);

    std::array<Slot, kKept + kBandLines> even, odd;                             // oldest first
    std::copy(even_.begin(), even_.end(), even.begin());
    std::copy(odd_.begin(), odd_.end(), odd.begin());
    for (uint32_t t = 0; t < kBandLines; ++t) {
        Slot sample, sums;
        for (uint32_t band = 0; band < kBands; ++band) sample[band] = bands[band * kBandLines + t];
        transform.dct4(sample.data(), sums.data());
        Slot &to_even = even[kKept + t], &to_odd = odd[kKept + t];
        for (uint32_t i = 0; i < kBands / 2; ++i) {
            to_even[i] = sums[7 - i];
            to_even[8 + i] = sums[i];
            to_odd[i] = sums[8 + i];
            to_odd[8 + i] = -sums[15 - i];
        }
    }
    for (uint32_t t = 0; t < kBandLines; ++t) {
        Slot sum{};
        for (uint32_t d = 0; d < kSlots; ++d) {
            const Slot &from = (d % 2 != 0 ? odd : even)[kKept + t - d], &tap = taps[d];
            for (uint32_t i = 0; i < kBands; ++i) sum[i] += from[i] * tap[i];
        }
        std::copy(sum.begin(), sum.end(), out + t * kBands);
    }
    std::copy(even.end() - kKept, even.end(), even_.begin());
    std::copy(odd.end() - kKept, odd.end(), odd_.begin());
}

}  // namespace nue::legacy::atrac::plus
