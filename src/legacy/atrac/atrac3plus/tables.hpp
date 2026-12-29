// The prefix codes and numbers of ATRAC3plus. The numbers come from the generated .inc files; which code belongs to what is said here.
#pragma once
#include "../common/prefix_code.hpp"
#include <array>
#include <cstdint>

namespace nue::legacy::atrac::plus {

struct Codes {
    Codes();
    std::array<PrefixCode, 4> word_length;              // differences modulo 8
    std::array<PrefixCode, 4> code_table;               // 0: two bits, 1: three bits, 2: differences of three bits, 3: the same against the first channel
    std::array<PrefixCode, 8> scale_factor;             // 0-3: differences modulo 64; 4-7: signed differences of four bits
    std::array<PrefixCode, 11> gain;                    // see gain_data.cpp
    std::array<PrefixCode, 7> tone;                     // see tones.cpp
    std::array<PrefixCode, 87> spectrum;
};
const Codes& codes();

struct Book {                                           // how the lines of a zone are coded
    const PrefixCode* code;
    uint32_t group;                                     // symbols that one bit can declare to be all zero; 1: there is no such bit
    uint32_t values, bits;                              // lines in a symbol, and the bits of each; the first line is in the lowest bits
    bool is_signed;                                     // otherwise a sign follows every line that is not zero
};
Book book(bool second_set, uint32_t table, uint32_t word_length);   // table 0-7, word length 1-7

float scale(uint32_t scale_factor);                     // 0-63: a third of a power of two each
float quantum(uint32_t word_length);                    // 0-7: the step between two values of a line, at scale 1

}  // namespace nue::legacy::atrac::plus
