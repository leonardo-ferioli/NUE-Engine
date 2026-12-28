// One A64 instruction: the word, the row of the table that it matches, and its fields by letter.
#pragma once
#include "decode/matcher.hpp"

#include <string>

namespace nue::legacy::arm::tool::a64 {

#define NAME(x) x,
enum class A64Op : uint16_t {
#include "decode/names/a64.inc"
};
#undef NAME

struct Insn {
    uint32_t offset = 0, word = 0;                  // offset: from the start of the image
    const Row* row = nullptr;                       // null: nothing that this processor has
    A64Op op() const { return row ? A64Op(row->op) : A64Op::UnallocatedEncoding; }
    bool is(A64Op o) const { return row && A64Op(row->op) == o; }
    bool valid() const { return row && A64Op(row->op) != A64Op::UnallocatedEncoding && A64Op(row->op) != A64Op::UDF; }
    uint32_t field(char letter) const { return row ? tool::field(*row, word, letter) : 0; }     // the letters of the pattern: d n m t u a for registers, i for immediates ...
    uint32_t bits(uint32_t high, uint32_t low) const { return word >> low & ((2u << (high - low)) - 1); }
    int64_t signed_bits(uint32_t high, uint32_t low) const { const uint32_t n = high - low + 1; return int64_t(uint64_t(bits(high, low)) << (64 - n)) >> (64 - n); }
    // Where b, bl, b.cond, cbz, tbz, adr, adrp and the literal loads point, from the start of the image; kNoTarget for the others. Below 0 is outside.
    int64_t target() const;
    bool ends_flow() const;                         // b, br, ret, brk, udf: the next word is not reached from here
};
inline constexpr int64_t kNoTarget = INT64_MIN;

// The A57, with the atomic instructions of ARMv8.1 and the ldapr of ARMv8.3 that late SDKs carry. A word that matches a pattern but has a combination of fields that the
// manual keeps for later (`reserved`) has no row either.
Insn decode(uint32_t offset, uint32_t word);
std::string format(const Insn& i);                  // for comments and messages: the name and the word, for now

const Table& table();                               // the rows, in the order in which they are tried
bool reserved(A64Op op, uint32_t word);             // decode/reserved.cpp: for the groups that emit/README.md calls integer, memory, atomic, flow and system
bool logical_immediate(uint32_t word, uint64_t& value);         // of and, orr, eor, ands: false for the encodings that mean nothing

}  // namespace nue::legacy::arm::tool::a64
