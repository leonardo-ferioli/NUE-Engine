// Writes sound units and frames of ATRAC3.
#pragma once
#include "atrac3/sound_unit.hpp"
#include "bit_writer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace atrac_test {
namespace three = nue::legacy::atrac::three;
namespace three_tables {
#include "atrac3/tables.inc"
}

inline constexpr std::array<uint32_t, 33> kThreeZones = {0,   8,   16,  24,  32,  40,  48,  56,  64,  80,  96,  112, 128, 144, 160, 176, 192,
                                                         224, 256, 288, 320, 352, 384, 416, 448, 480, 512, 576, 640, 704, 768, 896, 1024};
inline constexpr std::array<uint32_t, 8> kThreeBits = {0, 2, 3, 3, 4, 4, 5, 6};                 // of a mantissa of fixed length

inline const std::vector<CodeWriter>& three_codes() {   // by selector - 1
    static const std::vector<CodeWriter> all = [] {
        std::vector<CodeWriter> out;
        const uint8_t* symbols = three_tables::kMantissaSymbols;
        for (const auto& counts : three_tables::kMantissaCounts) {
            out.emplace_back(counts, symbols);
            symbols += out.back().words().size();
        }
        return out;
    }();
    return all;
}
inline uint32_t three_pair_symbol(int32_t one, int32_t two) {                   // selector 1: 31 (0,0); then (0,1) (0,-1) (1,0) (-1,0) (1,1) (1,-1) (-1,1) (-1,-1)
    if (one == 0) return two == 0 ? 31 : two > 0 ? 32 : 33;
    if (two == 0) return one > 0 ? 34 : 35;
    return one > 0 ? (two > 0 ? 36 : 37) : (two > 0 ? 38 : 39);
}
inline double three_scale(uint32_t scale_factor) { return std::pow(2.0, (scale_factor - 15.0) / 3.0); }
inline double three_quantum(uint32_t selector) {
    constexpr double most[8] = {0, 1, 2, 3, 4, 7, 15, 31};
    return 1.0 / (most[selector] + 0.5);
}

struct ThreePeak { uint32_t scale_factor = 0, line = 0; std::vector<int32_t> mantissas; };
struct ThreePeaks {                                     // a list of peaks of the same width
    uint32_t selector = 7, width = 4;
    bool fixed_length = false;
    std::vector<ThreePeak> peaks;                       // by quarters of bands, ascending
};
struct ThreeUnit {                                      // what the writer writes
    uint32_t bands = 4, zones = 32;
    bool fixed_length = false;
    std::array<nue::legacy::atrac::GainCurve, 4> gain{};
    std::vector<ThreePeaks> peaks;
    uint32_t peak_lengths = 3;                          // 0 all prefix codes, 1 all fixed, 3 each list for itself
    std::array<uint32_t, 32> selector{}, scale_factor{};
    std::array<int32_t, 1024> mantissa{};
};

inline bool put_mantissas(BitWriter& out, uint32_t selector, bool fixed_length, const int32_t* values, uint32_t count) {
    bool right = true;
    for (uint32_t i = 0; i < count; ++i) {
        if (fixed_length) {
            out.put(static_cast<uint32_t>(values[i]) & ((1u << kThreeBits[selector]) - 1), kThreeBits[selector]);
        } else if (selector != 1) {
            right &= three_codes()[selector - 1].put(out, static_cast<uint32_t>(values[i] + 31));
        } else {
            right &= three_codes()[0].put(out, three_pair_symbol(values[i], values[i + 1]));
            ++i;
        }
    }
    return right;
}

inline bool put_unit(BitWriter& out, const ThreeUnit& unit, bool second_of_joint = false) {
    bool right = true;
    if (second_of_joint) out.put(3, 2);
    else out.put(0x28, 6);
    out.put(unit.bands - 1, 2);
    for (uint32_t band = 0; band < unit.bands; ++band) {
        const auto& curve = unit.gain[band];
        out.put(curve.points, 3);
        for (uint32_t i = 0; i < curve.points; ++i) out.put(curve.level[i], 4), out.put(curve.place[i], 5);
    }
    out.put(static_cast<uint32_t>(unit.peaks.size()), 5);
    if (!unit.peaks.empty()) out.put(unit.peak_lengths, 2);
    for (const ThreePeaks& list : unit.peaks) {
        const auto in_quarter = [&](uint32_t quarter) {
            return static_cast<uint32_t>(std::count_if(list.peaks.begin(), list.peaks.end(), [&](const ThreePeak& peak) { return peak.line / 64 == quarter; }));
        };
        std::array<bool, 4> has{};
        for (const ThreePeak& peak : list.peaks) has[peak.line / 256] = true;
        for (uint32_t band = 0; band < unit.bands; ++band) out.flag(has[band]);
        out.put(list.width - 1, 3);
        out.put(list.selector, 3);
        if (unit.peak_lengths == 3) out.flag(list.fixed_length);
        const bool fixed_length = unit.peak_lengths == 3 ? list.fixed_length : unit.peak_lengths == 1;
        for (uint32_t quarter = 0; quarter < unit.bands * 4; ++quarter) {
            if (!has[quarter / 4]) continue;
            out.put(in_quarter(quarter), 3);
            for (const ThreePeak& peak : list.peaks) {
                if (peak.line / 64 != quarter) continue;
                out.put(peak.scale_factor, 6);
                out.put(peak.line % 64, 6);
                right &= put_mantissas(out, list.selector, fixed_length, peak.mantissas.data(), std::min(list.width, 1024 - peak.line));
            }
        }
    }
    out.put(unit.zones - 1, 5);
    out.flag(unit.fixed_length);
    for (uint32_t zone = 0; zone < unit.zones; ++zone) out.put(unit.selector[zone], 3);
    for (uint32_t zone = 0; zone < unit.zones; ++zone)
        if (unit.selector[zone] != 0) out.put(unit.scale_factor[zone], 6);
    for (uint32_t zone = 0; zone < unit.zones; ++zone)
        if (unit.selector[zone] != 0)
            right &= put_mantissas(out, unit.selector[zone], unit.fixed_length, &unit.mantissa[kThreeZones[zone]], kThreeZones[zone + 1] - kThreeZones[zone]);
    return right;
}

struct ThreeStereo { bool other_side = false; uint32_t weight = 7; std::array<uint32_t, 4> matrix{3, 3, 3, 3}; };

// A frame of `size` bytes, or nothing if the units do not fit.
inline std::vector<uint8_t> three_frame(const std::vector<ThreeUnit>& units, size_t size) {
    std::vector<uint8_t> out;
    for (const ThreeUnit& unit : units) {
        BitWriter bits;
        if (!put_unit(bits, unit)) return {};
        const auto bytes = bits.bytes(size / units.size());
        out.insert(out.end(), bytes.begin(), bytes.end());
    }
    return out.size() == size ? out : std::vector<uint8_t>{};
}
inline std::vector<uint8_t> three_joint_frame(const ThreeUnit& one, const ThreeUnit& two, const ThreeStereo& stereo, size_t size) {
    BitWriter front, back;
    if (!put_unit(front, one)) return {};
    back.flag(stereo.other_side);
    back.put(stereo.weight, 3);
    for (uint32_t matrix : stereo.matrix) back.put(matrix, 2);
    if (!put_unit(back, two, true)) return {};
    std::vector<uint8_t> out = front.bytes(), behind = back.bytes();
    if (out.size() + behind.size() > size) return {};
    out.resize(size - behind.size(), 0xF8);             // what lies between the two units; from the end it is skipped
    out.insert(out.end(), behind.rbegin(), behind.rend());
    return out;
}

}  // namespace atrac_test
