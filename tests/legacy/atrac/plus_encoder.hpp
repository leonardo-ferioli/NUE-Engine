// A small encoder of ATRAC3plus: from sound to the lines of its frames. Everything by its definition, a sum for each number, so that it shares nothing with the decoder's fast ways.
#pragma once
#include "atrac3plus/block.hpp"
#include "atrac3plus/tables.hpp"
#include "sound.hpp"
#include <array>

namespace atrac_test {
namespace plus = nue::legacy::atrac::plus;
namespace plus_filter {
#include "atrac3plus/prototype.inc"
}

inline constexpr size_t kPlusLate = 2048 + 383;         // the decoder's sound against the encoder's: one frame of overlap and the taps of the filter

// Tap n of a band's filter: the low-pass filter moved to the middle of the band.
inline double band_tap(uint32_t band, uint32_t n) {
    const double tap = plus_filter::kPrototypeHalf[n < 192 ? n : 383 - n];
    return tap / 1024 * std::cos(std::numbers::pi / 32 * (2 * band + 1) * (n - 7.5));
}
using PlusBands = std::array<Sound, plus::kBands>;
inline PlusBands split_bands(const Sound& sound) {
    PlusBands out;
    for (uint32_t band = 0; band < plus::kBands; ++band) {
        std::array<double, 384> taps;
        for (uint32_t n = 0; n < 384; ++n) taps[n] = band_tap(band, n) * 0x4000000;
        out[band].resize(sound.size() / plus::kBands);
        for (size_t s = 0; s < out[band].size(); ++s) {
            double sum = 0;
            for (size_t n = 383 - std::min<size_t>(383, 16 * s); n < 384; ++n) sum += sound[16 * s + n - 383] * taps[n];
            out[band][s] = sum;
        }
    }
    return out;
}

inline double plus_window(bool steep, uint32_t i) {     // rising, over 128 samples
    if (!steep) return std::sin((i + 0.5) * std::numbers::pi / 256);
    return i < 32 ? 0 : i >= 96 ? 1 : std::sin((i - 32 + 0.5) * std::numbers::pi / 128);
}

// The lines of one band in one frame, whose transform begins 128 samples before the frame's own.
inline std::array<double, plus::kBandLines> band_lines(const Sound& band, size_t frame, bool odd_band, bool steep_in, bool steep_out, const nue::legacy::atrac::GainCurve& before,
                                                       const nue::legacy::atrac::GainCurve& now) {
    static const std::array<double, 1024> cosine = [] {
        std::array<double, 1024> out;
        for (uint32_t i = 0; i < 1024; ++i) out[i] = std::cos(std::numbers::pi / 512 * i);
        return out;
    }();
    std::array<double, 256> levelled{};
    for (uint32_t n = 0; n < 256; ++n) {
        const size_t at = 128 * frame + n;
        if (at < 128 || at - 128 >= band.size()) continue;
        const double window = n < 128 ? plus_window(steep_in, n) : plus_window(steep_out, 255 - n);
        levelled[n] = band[at - 128] * window / levelling(nue::legacy::atrac::kGainAtrac3plus, before, now, n, 128);
    }
    std::array<double, plus::kBandLines> out;
    for (uint32_t k = 0; k < 128; ++k) {
        double sum = 0;
        for (uint32_t n = 0; n < 256; ++n) sum += levelled[n] * cosine[(2 * n + 129) * (2 * k + 1) % 1024];
        out[odd_band ? 127 - k : k] = sum / 64;
    }
    return out;
}

// Word length 7 everywhere, and the smallest scale factors that hold the lines.
inline void quantise(const std::array<double, plus::kLines>& lines, uint32_t zones, plus::Channel& out) {
    for (uint32_t zone = 0; zone < zones; ++zone) {
        double most = 0;
        for (uint32_t i = plus::kZoneEdge[zone]; i < plus::kZoneEdge[zone + 1]; ++i) most = std::max(most, std::abs(lines[i]));
        uint32_t factor = 0;
        const auto step = [&] { return static_cast<double>(plus::scale(factor)) * static_cast<double>(plus::quantum(7)); };
        while (factor < 63 && most > 31.4 * step()) ++factor;
        out.word_length[zone] = 7;
        out.scale_factor[zone] = static_cast<uint8_t>(factor);
        for (uint32_t i = plus::kZoneEdge[zone]; i < plus::kZoneEdge[zone + 1]; ++i)
            out.line[i] = static_cast<int16_t>(std::clamp(static_cast<int32_t>(std::lround(lines[i] / step())), -31, 31));
    }
}
// A whole frame of one channel; the curves and windows are those that stand in the two blocks.
inline void encode(const PlusBands& bands, size_t frame, const plus::Channel& before, plus::Channel& now) {
    std::array<double, plus::kLines> lines;
    for (uint32_t band = 0; band < plus::kBands; ++band) {
        const auto part = band_lines(bands[band], frame, band % 2 != 0, before.steep[band], now.steep[band], before.gain[band], now.gain[band]);
        std::copy(part.begin(), part.end(), lines.begin() + band * plus::kBandLines);
    }
    quantise(lines, plus::kZones, now);
}

}  // namespace atrac_test
