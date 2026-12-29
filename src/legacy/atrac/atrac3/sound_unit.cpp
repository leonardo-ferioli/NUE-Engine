#include "sound_unit.hpp"
#include "../common/prefix_code.hpp"
#include <algorithm>
#include <cmath>

namespace nue::legacy::atrac::three {
namespace {
#include "tables.inc"

// The lines are quantised in up to 32 zones, narrow ones below and wide ones above.
constexpr std::array<uint16_t, 33> kZoneEdge = {0,   8,   16,  24,  32,  40,  48,  56,  64,  80,  96,  112, 128, 144, 160, 176, 192,
                                                224, 256, 288, 320, 352, 384, 416, 448, 480, 512, 576, 640, 704, 768, 896, 1024};
constexpr uint32_t kMostTones = 64;

const std::array<PrefixCode, 7>& codes() {
    static const std::array<PrefixCode, 7> all = [] {
        std::array<PrefixCode, 7> out;
        const uint8_t* symbols = kMantissaSymbols;
        for (size_t i = 0; i < out.size(); ++i) {
            out[i] = PrefixCode(kMantissaCounts[i], symbols);
            symbols += out[i].size();
        }
        return out;
    }();
    return all;
}

float scale(uint32_t scale_factor) {                    // thirds of a power of two
    static const std::array<float, 64> table = [] {
        std::array<float, 64> out{};
        for (uint32_t i = 0; i < 64; ++i) out[i] = static_cast<float>(std::exp2((static_cast<double>(i) - 15.0) / 3.0));
        return out;
    }();
    return table[scale_factor];
}
float quantum(uint32_t selector) {                      // the largest mantissa is half a step below the scale
    constexpr uint8_t most[8] = {0, 1, 2, 3, 4, 7, 15, 31};
    return 1.0f / (static_cast<float>(most[selector]) + 0.5f);
}

bool read_gain(BitReader& in, uint32_t bands, std::array<GainCurve, kBands>& out) {
    out.fill({});
    for (uint32_t band = 0; band < bands; ++band) {
        GainCurve& curve = out[band];
        curve.points = in.take(3);
        for (uint32_t point = 0; point < curve.points; ++point) {
            curve.level[point] = static_cast<uint8_t>(in.take(4));
            curve.place[point] = static_cast<uint8_t>(in.take(5));
            if (point != 0 && curve.place[point] <= curve.place[point - 1]) return false;
        }
    }
    return true;
}

// Peaks that stand out of the spectrum are coded apart, a few lines each, and added to it. They come in lists; a list says for every quarter of a band how many peaks it has there.
// `end`: behind the last of their lines.
bool read_peaks(BitReader& in, uint32_t bands, std::array<float, kLines>& line, uint32_t& end) {
    end = 0;
    const uint32_t lists = in.take(5);
    if (lists == 0) return true;
    const uint32_t lengths = in.take(2);                                        // 0: all prefix codes, 1: all of fixed length, 3: each list says
    if (lengths == 2) return false;
    uint32_t total = 0;
    for (uint32_t list = 0; list < lists; ++list) {
        std::array<bool, kBands> has{};
        for (uint32_t band = 0; band < bands; ++band) has[band] = in.flag();
        const uint32_t width = in.take(3) + 1, selector = in.take(3);
        if (selector < 2) return false;
        const bool fixed_length = lengths == 3 ? in.flag() : lengths == 1;
        for (uint32_t quarter = 0; quarter < bands * 4; ++quarter) {
            if (!has[quarter / 4]) continue;
            const uint32_t peaks = in.take(3);
            if (total + peaks > kMostTones) return false;
            total += peaks;
            for (uint32_t peak = 0; peak < peaks; ++peak) {
                const float step = scale(in.take(6)) * quantum(selector);
                const uint32_t begin = quarter * 64 + in.take(6), count = std::min(width, kLines - begin);
                std::array<int32_t, 8> mantissa{};
                read_mantissas(in, selector, fixed_length, mantissa.data(), count);
                for (uint32_t i = 0; i < count; ++i) line[begin + i] += static_cast<float>(mantissa[i]) * step;
                end = std::max(end, begin + count);
            }
        }
    }
    return true;
}

// The lines of the spectrum. Returns behind the last zone.
uint32_t read_spectrum(BitReader& in, std::array<float, kLines>& line) {
    const uint32_t zones = in.take(5) + 1;
    const bool fixed_length = in.flag();
    std::array<uint8_t, 32> selector{}, scale_factor{};
    for (uint32_t zone = 0; zone < zones; ++zone) selector[zone] = static_cast<uint8_t>(in.take(3));
    for (uint32_t zone = 0; zone < zones; ++zone)
        if (selector[zone] != 0) scale_factor[zone] = static_cast<uint8_t>(in.take(6));
    for (uint32_t zone = 0; zone < zones; ++zone) {
        if (selector[zone] == 0) continue;
        const uint32_t begin = kZoneEdge[zone], count = kZoneEdge[zone + 1] - begin;
        std::array<int32_t, 128> mantissa;
        read_mantissas(in, selector[zone], fixed_length, mantissa.data(), count);
        const float step = scale(scale_factor[zone]) * quantum(selector[zone]);
        for (uint32_t i = 0; i < count; ++i) line[begin + i] += static_cast<float>(mantissa[i]) * step;
    }
    return kZoneEdge[zones];
}
}  // namespace

void read_mantissas(BitReader& in, uint32_t selector, bool fixed_length, int32_t* out, uint32_t count) {
    constexpr uint8_t kBits[8] = {0, 2, 3, 3, 4, 4, 5, 6};
    if (fixed_length) {
        for (uint32_t i = 0; i < count; ++i) out[i] = signed_bits(in.take(kBits[selector]), kBits[selector]);
        return;
    }
    const PrefixCode& code = codes()[selector - 1];
    if (selector != 1) {
        for (uint32_t i = 0; i < count; ++i) out[i] = static_cast<int32_t>(code.read(in)) - 31;
        return;
    }
    static constexpr int8_t kPairs[9][2] = {{0, 0}, {0, 1}, {0, -1}, {1, 0}, {-1, 0}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    for (uint32_t i = 0; i + 1 < count; i += 2) {
        const int8_t* pair = kPairs[code.read(in) - 31];
        out[i] = pair[0];
        out[i + 1] = pair[1];
    }
}

bool read_sound_unit(BitReader& in, uint32_t mark_bits, uint32_t mark, SoundUnit& out) {
    if (in.take(mark_bits) != mark) return false;
    const uint32_t bands = in.take(2) + 1;                                      // for gain control and peaks; the spectrum goes as far as its zones do
    out.line.fill(0.0f);
    if (!read_gain(in, bands, out.gain)) return false;
    uint32_t peaks_end = 0;
    if (!read_peaks(in, bands, out.line, peaks_end)) return false;
    const uint32_t end = std::max(read_spectrum(in, out.line), peaks_end);
    out.bands = (end + kBandLines - 1) / kBandLines;
    return true;
}

}  // namespace nue::legacy::atrac::three
