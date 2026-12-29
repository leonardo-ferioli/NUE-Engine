// The prefix codes of ATRAC3plus for writing.
#pragma once
#include "bit_writer.hpp"
#include <vector>

namespace atrac_test::plus_codes {
#include "atrac3plus/side_codes.inc"
#include "atrac3plus/spectrum_codes.inc"

template <size_t N>
std::vector<CodeWriter> list(const uint8_t (&counts)[N][12], const uint8_t* symbols) {
    std::vector<CodeWriter> out;
    for (size_t i = 0; i < N; ++i) {
        out.emplace_back(counts[i], symbols);
        symbols += out.back().words().size();
    }
    return out;
}
inline const std::vector<CodeWriter>& word_length() { static const auto all = list(kWordLengthCounts, kWordLengthSymbols); return all; }
inline const std::vector<CodeWriter>& code_table() { static const auto all = list(kCodeTableCounts, kCodeTableSymbols); return all; }
inline const std::vector<CodeWriter>& scale_factor() { static const auto all = list(kScaleFactorCounts, kScaleFactorSymbols); return all; }
inline const std::vector<CodeWriter>& gain() { static const auto all = list(kGainCounts, kGainSymbols); return all; }
inline const std::vector<CodeWriter>& tone() { static const auto all = list(kToneCounts, kToneSymbols); return all; }
inline const std::vector<CodeWriter>& spectrum() { static const auto all = list(kSpectrumCounts, kSpectrumSymbols); return all; }

struct Book { const CodeWriter* code; uint32_t group, values, bits; bool is_signed; };
inline Book book(bool second_set, uint32_t table, uint32_t word_length) {
    const uint8_t* row = kSpectrumBooks[(second_set ? 56 : 0) + table * 7 + word_length - 1];
    return {&spectrum()[row[0]], row[1], row[2], row[3], row[4] != 0};
}
}  // namespace atrac_test::plus_codes
