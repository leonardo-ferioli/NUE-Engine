#include "tables.hpp"
#include <cmath>
#include <cstddef>

namespace nue::legacy::atrac::plus {
namespace {
#include "side_codes.inc"
#include "spectrum_codes.inc"

template <size_t N>
void build(std::array<PrefixCode, N>& codes, const uint8_t (&counts)[N][PrefixCode::kLongest], const uint8_t* symbols) {
    for (size_t i = 0; i < N; ++i) {
        codes[i] = PrefixCode(counts[i], symbols);
        symbols += codes[i].size();
    }
}
}  // namespace

Codes::Codes() {
    build(word_length, kWordLengthCounts, kWordLengthSymbols);
    build(code_table, kCodeTableCounts, kCodeTableSymbols);
    build(scale_factor, kScaleFactorCounts, kScaleFactorSymbols);
    build(gain, kGainCounts, kGainSymbols);
    build(tone, kToneCounts, kToneSymbols);
    build(spectrum, kSpectrumCounts, kSpectrumSymbols);
}

const Codes& codes() {
    static const Codes all;
    return all;
}

Book book(bool second_set, uint32_t table, uint32_t word_length) {
    const uint8_t* row = kSpectrumBooks[((second_set ? 8 : 0) + table) * 7 + word_length - 1];
    return {&codes().spectrum[row[0]], row[1], row[2], row[3], row[4] != 0};
}

// Three mantissas and a power of two: the format has these numbers in 16 bits, a little off from exact thirds. 32768 is full scale; the filter bank divides by it.
float scale(uint32_t scale_factor) {
    static const std::array<float, 64> table = [] {
        constexpr float mantissa[3] = {58410.0f / 2.0f, 36796.0f, 46360.0f};
        std::array<float, 64> out{};
        for (uint32_t i = 0; i < 64; ++i) out[i] = std::ldexp(mantissa[i % 3], static_cast<int>(i / 3) - 20);
        return out;
    }();
    return table[scale_factor];
}

// About 1.122 / (2 n + 1), where n is the largest value of a line: 1, 2, 3, 5, 7, 15, 31. Again the format's own roundings.
float quantum(uint32_t word_length) {
    static const std::array<float, 8> table = {0.0f,
                                               49022.0f / 65536.0f,
                                               58828.0f / 131072.0f,
                                               42020.0f / 131072.0f,
                                               53478.0f / 262144.0f,
                                               39218.0f / 262144.0f,
                                               37954.0f / 524288.0f,
                                               37350.0f / 1048576.0f};
    return table[word_length];
}

}  // namespace nue::legacy::atrac::plus
