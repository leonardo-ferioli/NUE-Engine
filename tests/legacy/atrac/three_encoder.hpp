// A small encoder of ATRAC3: from sound to the lines of its frames, by the definitions.
#pragma once
#include "sound.hpp"
#include "three_writer.hpp"

namespace atrac_test {

inline constexpr size_t kThreeLate = 1024 + 3 * 46;     // the decoder's sound against the encoder's: one frame of overlap and the taps of both splits

using ThreeBands = std::array<Sound, three::kBands>;
struct Halves { Sound low, high; };
inline Halves split_in_two(const Sound& sound) {
    Halves out;
    const auto tap = [](size_t i) { return static_cast<double>(three_tables::kSplitterHalf[i < 24 ? i : 47 - i]); };
    for (size_t j = 0; j < sound.size() / 2; ++j) {
        double even = 0, odd = 0;
        for (size_t i = 46 - std::min<size_t>(46, 2 * j); i < 48; i += 2) {
            even += sound[2 * j + i - 46] * tap(i);
            odd += sound[2 * j + i - 45] * tap(i + 1);
        }
        out.low.push_back(even + odd);
        out.high.push_back(odd - even);
    }
    return out;
}
inline ThreeBands split_in_four(const Sound& sound) {
    const Halves all = split_in_two(sound), low = split_in_two(all.low), high = split_in_two(all.high);
    return {low.low, low.high, high.high, high.low};    // the upper half stands upside down after the first split
}

inline std::array<double, three::kBandLines> three_band_lines(const Sound& band, size_t frame, bool odd_band, const nue::legacy::atrac::GainCurve& before,
                                                              const nue::legacy::atrac::GainCurve& now) {
    static const std::array<double, 2048> cosine = [] {
        std::array<double, 2048> out;
        for (uint32_t i = 0; i < 2048; ++i) out[i] = std::cos(std::numbers::pi / 1024 * i);
        return out;
    }();
    std::array<double, 512> levelled{};
    for (uint32_t n = 0; n < 512; ++n) {
        const size_t at = 256 * frame + n;
        if (at < 256 || at - 256 >= band.size()) continue;
        const uint32_t from_edge = n < 256 ? n : 511 - n;
        const double window = 0.5 + 0.5 * std::sin(((from_edge + 0.5) / 256 - 0.5) * std::numbers::pi);
        levelled[n] = band[at - 256] * window / levelling(nue::legacy::atrac::kGainAtrac3, before, now, n, 256);
    }
    std::array<double, three::kBandLines> out;
    for (uint32_t k = 0; k < 256; ++k) {
        double sum = 0;
        for (uint32_t n = 0; n < 512; ++n) sum += levelled[n] * cosine[(2 * n + 257) * (2 * k + 1) % 2048];
        out[odd_band ? 255 - k : k] = -32768.0 / 128 * sum;
    }
    return out;
}

// Selector 7 everywhere, and the smallest scale factors that hold the lines. The curves of `out` are used, those of the frame before are `before`.
inline void three_encode(const ThreeBands& bands, size_t frame, const ThreeUnit& before, ThreeUnit& out) {
    std::array<double, three::kLines> lines;
    for (uint32_t band = 0; band < three::kBands; ++band) {
        const auto part = three_band_lines(bands[band], frame, band % 2 != 0, before.gain[band], out.gain[band]);
        std::copy(part.begin(), part.end(), lines.begin() + band * three::kBandLines);
    }
    for (uint32_t zone = 0; zone < 32; ++zone) {
        double most = 0;
        for (uint32_t i = kThreeZones[zone]; i < kThreeZones[zone + 1]; ++i) most = std::max(most, std::abs(lines[i]));
        uint32_t factor = 0;
        while (factor < 63 && most > 31.4 * three_scale(factor) * three_quantum(7)) ++factor;
        const double step = three_scale(factor) * three_quantum(7);
        out.selector[zone] = 7;
        out.scale_factor[zone] = factor;
        for (uint32_t i = kThreeZones[zone]; i < kThreeZones[zone + 1]; ++i) out.mantissa[i] = std::clamp(static_cast<int32_t>(std::lround(lines[i] / step)), -31, 31);
    }
}

}  // namespace atrac_test
