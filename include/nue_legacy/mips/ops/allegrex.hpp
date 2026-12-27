// The PSP's additions for whole numbers: bit fields, bit reversal, byte swaps, minimum and maximum, multiply and add. Called by generated code and by the interpreter.
//
// `lsb`, `size` and `msb` are the fields of the instruction as the assembler writes them: ext rt, rs, lsb, size; ins rt, rs, lsb, size with msb = lsb + size - 1. The word holds size - 1 for ext and msb for ins, so a
// field can go over the top of the register (lsb + size > 32), or end before it begins (msb < lsb). ext then gives the bits that there are, ins changes nothing: so PPSSPP describes them (Interpreter.cpp).
#pragma once

#include "nue_legacy/mips/registers.hpp"

namespace nue::legacy::mips::ops::allegrex {

// ---- bit fields. lsb 0 to 31, size 1 to 32
inline uint32_t mask_of(unsigned size) { return size >= 32 ? 0xFFFFFFFFu : (1u << size) - 1; }
inline uint32_t ext(uint32_t rs, unsigned lsb, unsigned size) { return rs >> lsb & mask_of(size); }
inline uint32_t ins(uint32_t rt, uint32_t rs, unsigned lsb, unsigned msb) {
    if (msb < lsb) return rt;
    const uint32_t field = mask_of(msb - lsb + 1) << lsb;
    return (rt & ~field) | (rs << lsb & field);
}

// ---- the order of bits and bytes
inline uint32_t seb(uint32_t v) { return uint32_t(int32_t(int8_t(uint8_t(v)))); }
inline uint32_t seh(uint32_t v) { return uint32_t(int32_t(int16_t(uint16_t(v)))); }
inline uint32_t wsbh(uint32_t v) { return (v & 0x00FF00FFu) << 8 | (v >> 8 & 0x00FF00FFu); }                      // the two bytes of each half
inline uint32_t wsbw(uint32_t v) { return v << 24 | (v & 0xFF00u) << 8 | (v >> 8 & 0xFF00u) | v >> 24; }          // the four bytes of the word
inline uint32_t bitrev(uint32_t v) {
    v = (v & 0x55555555u) << 1 | (v >> 1 & 0x55555555u);
    v = (v & 0x33333333u) << 2 | (v >> 2 & 0x33333333u);
    v = (v & 0x0F0F0F0Fu) << 4 | (v >> 4 & 0x0F0F0F0Fu);
    return wsbw(v);
}
inline uint32_t rotr(uint32_t v, unsigned by) { return v >> (by & 31) | v << (-by & 31); }

// ---- counting from the top: 32 when there is no bit to stop at
inline uint32_t clz(uint32_t v) { return v ? uint32_t(__builtin_clz(v)) : 32u; }
inline uint32_t clo(uint32_t v) { return clz(~v); }

// ---- signed
inline uint32_t max(uint32_t a, uint32_t b) { return int32_t(a) > int32_t(b) ? a : b; }
inline uint32_t min(uint32_t a, uint32_t b) { return int32_t(a) < int32_t(b) ? a : b; }

// ---- hi and lo as one number of 64 bits
inline uint64_t hi_lo(const Reg32& hi, const Reg32& lo) { return uint64_t(hi.u32) << 32 | lo.u32; }
inline void set_hi_lo(Reg32& hi, Reg32& lo, uint64_t v) { lo.u32 = uint32_t(v); hi.u32 = uint32_t(v >> 32); }
inline uint64_t signed_product(uint32_t a, uint32_t b) { return uint64_t(int64_t(int32_t(a)) * int64_t(int32_t(b))); }
inline void madd(Reg32& hi, Reg32& lo, uint32_t a, uint32_t b) { set_hi_lo(hi, lo, hi_lo(hi, lo) + signed_product(a, b)); }
inline void maddu(Reg32& hi, Reg32& lo, uint32_t a, uint32_t b) { set_hi_lo(hi, lo, hi_lo(hi, lo) + uint64_t(a) * b); }
inline void msub(Reg32& hi, Reg32& lo, uint32_t a, uint32_t b) { set_hi_lo(hi, lo, hi_lo(hi, lo) - signed_product(a, b)); }
inline void msubu(Reg32& hi, Reg32& lo, uint32_t a, uint32_t b) { set_hi_lo(hi, lo, hi_lo(hi, lo) - uint64_t(a) * b); }

}  // namespace nue::legacy::mips::ops::allegrex
