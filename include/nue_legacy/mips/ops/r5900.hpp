// The Emotion Engine's additions for whole numbers outside the parallel ones: the second multiplier, multiplication that adds, the shift amount register, plzcw. Called by generated code and by the
// interpreter.
//
// `hi` and `lo` are the 128-bit registers of the context. Pair 0 is their lower half (HI, LO), pair 1 the upper one (HI1, LO1); an instruction of one pair leaves the other as it was. Both multipliers look at the
// low 32 bits of their operands and write 32-bit results, each sign extended to 64 bits. The multiplications also give the low word to rd: it is what they return, for set32.
// The results are those that a console gave (ps2autotests, tests/cpu/ee/muldiv, tests/cpu/ee_simd/{funnel,logic}).
#pragma once

#include "nue_legacy/mips/ops/integer.hpp"

#include <bit>

namespace nue::legacy::mips::ops::r5900 {

// What madd adds to: the low words of the pair, side by side.
template <unsigned Pair> inline uint64_t accumulator(const Reg128& hi, const Reg128& lo) { return uint64_t(hi.u32[2 * Pair]) << 32 | lo.u32[2 * Pair]; }
template <unsigned Pair> inline uint32_t set_accumulator(Reg128& hi, Reg128& lo, uint64_t v) {
    static_assert(Pair < 2);
    lo.s64[Pair] = int32_t(uint32_t(v));
    hi.s64[Pair] = int32_t(uint32_t(v >> 32));
    return uint32_t(v);
}
inline uint64_t product(uint32_t a, uint32_t b) { return uint64_t(int64_t(int32_t(a)) * int64_t(int32_t(b))); }
inline uint64_t product_unsigned(uint32_t a, uint32_t b) { return uint64_t(a) * b; }

template <unsigned Pair> inline uint32_t mult(Reg128& hi, Reg128& lo, uint32_t a, uint32_t b) { return set_accumulator<Pair>(hi, lo, product(a, b)); }
template <unsigned Pair> inline uint32_t multu(Reg128& hi, Reg128& lo, uint32_t a, uint32_t b) { return set_accumulator<Pair>(hi, lo, product_unsigned(a, b)); }
template <unsigned Pair> inline uint32_t madd(Reg128& hi, Reg128& lo, uint32_t a, uint32_t b) { return set_accumulator<Pair>(hi, lo, accumulator<Pair>(hi, lo) + product(a, b)); }
template <unsigned Pair> inline uint32_t maddu(Reg128& hi, Reg128& lo, uint32_t a, uint32_t b) { return set_accumulator<Pair>(hi, lo, accumulator<Pair>(hi, lo) + product_unsigned(a, b)); }

// The divider, with the answers of ops/integer.hpp for a zero divisor and for 0x80000000 / -1. div and divu themselves are there; these are the ones that name a pair.
template <unsigned Pair> inline void div(Reg128& hi, Reg128& lo, uint32_t a, uint32_t b) {
    static_assert(Pair < 2);
    Reg64 h = {}, l = {};
    integer::div(h, l, a, b);
    hi.u64[Pair] = h.u64;
    lo.u64[Pair] = l.u64;
}
template <unsigned Pair> inline void divu(Reg128& hi, Reg128& lo, uint32_t a, uint32_t b) {
    static_assert(Pair < 2);
    Reg64 h = {}, l = {};
    integer::divu(h, l, a, b);
    hi.u64[Pair] = h.u64;
    lo.u64[Pair] = l.u64;
}

// The shift amount of qfsrv, kept in bytes: what mtsa, mtsab (a number of bytes) and mtsah (of halfwords) leave in ctx.sa. The exclusive or is part of the instruction. mfsa gives the number back.
inline uint32_t mtsa(uint32_t v) { return v & 15; }
inline uint32_t mtsab(uint32_t v, uint32_t immediate) { return (v ^ immediate) & 15; }
inline uint32_t mtsah(uint32_t v, uint32_t immediate) { return ((v ^ immediate) & 7) * 2; }

// Of each of the two low words: how many bits after the sign bit are the same as it. The upper half of rd stays, so this is a 64-bit result.
inline uint32_t leading_sign_bits(uint32_t v) { return uint32_t(std::countl_zero(v >> 31 ? ~v : v)) - 1; }
inline uint64_t plzcw(uint64_t v) { return uint64_t(leading_sign_bits(uint32_t(v >> 32))) << 32 | leading_sign_bits(uint32_t(v)); }

}  // namespace nue::legacy::mips::ops::r5900
