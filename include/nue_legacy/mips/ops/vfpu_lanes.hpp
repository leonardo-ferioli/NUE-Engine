// What the operations of the PSP's vector unit work on: up to four numbers at a time, and where a register's numbers are in the context.
//
//   put(ctx, vadd(3, get(ctx, 32, 33, 34), get(ctx, 48, 49, 50)), 16, 17, 18);          vadd.t C100, C200, C300
//
// The context keeps S<matrix><column><row> at v[matrix * 16 + column * 4 + row]. A 7-bit register number means a single, a pair, a triple, a quad or a matrix, as the instruction's size says; elements() tells which
// numbers those are, and the recompiler writes them into the code as constants. A Lanes holds the bits of whatever is in the registers: singles, whole numbers, pairs of halves.
//
// The mapping of the numbers follows ghidra-allegrex (Apache-2.0, https://github.com/kotcrab/ghidra-allegrex 4e46aa14, data/languages/allegrexVfpuBase.sinc: the pictures and tables of names at its head).
// Quads and 4x4 matrices with bit 6 set (C002, R020, M002) are not in its pictures; PPSSPP has them begin in the third place and go round, and so does this.
#pragma once

#include "nue_legacy/mips/context.hpp"

#include <cstdint>
#include <cstring>

namespace nue::legacy::mips::ops::vfpu {

// Four lanes, 0 = x .. 3 = w, as clang and GCC know them on every processor: + - * / and & | ^ ~ work on all four, and a cast between the three types keeps the bits.
using Lanes = float __attribute__((vector_size(16)));
using Words = uint32_t __attribute__((vector_size(16)));
using Whole = int32_t __attribute__((vector_size(16)));

inline constexpr uint32_t kSign = 0x80000000u, kInfinity = 0x7F800000u, kMagnitude = 0x7FFFFFFFu, kOne = 0x3F800000u;
inline constexpr uint32_t kNan = 0x7F800001u;                                          // the one that the unit makes itself

inline uint32_t bits(float v) { uint32_t b; std::memcpy(&b, &v, sizeof b); return b; }
inline float number(uint32_t b) { float v; std::memcpy(&v, &b, sizeof v); return v; }
inline bool is_nan(uint32_t b) { return (b & kMagnitude) > kInfinity; }
inline Words splat(uint32_t v) { return Words{v, v, v, v}; }
inline Lanes same(float v) { return Lanes{v, v, v, v}; }
inline Words choose(Words where, Words yes, Words no) { return (yes & where) | (no & ~where); }                 // `where`: all bits of a lane, or none
inline bool any(Words w) { uint64_t halves[2]; std::memcpy(halves, &w, sizeof halves); return (halves[0] | halves[1]) != 0; }

// ---------------------------------------------------------------------------------------------------- register numbers
struct Elements { uint8_t e[4]; };
// Of a vector of n numbers. A single: bits 0-1 column, 2-4 matrix, 5-6 row. The others: bit 5 says whether bits 0-1 are the column (C) or the row (R), and the numbers go along the other way, from 0 or 2 on (bit 6), a
// triple from 0 or 1 on.
constexpr Elements elements(unsigned reg, unsigned n) {
    const unsigned base = (reg >> 2 & 7) * 16, across = reg & 3;
    Elements out = {};
    if (n == 1) { out.e[0] = uint8_t(base + across * 4 + (reg >> 5 & 3)); return out; }
    const unsigned first = n == 3 ? reg >> 6 & 1 : reg >> 5 & 2;
    for (unsigned i = 0; i < n; ++i) {
        const unsigned along = (first + i) & 3;
        out.e[i] = uint8_t(base + (reg & 0x20 ? along * 4 + across : across * 4 + along));
    }
    return out;
}
// A matrix of n by n is n vectors beside each other: the columns of an M, the rows of an E. The register number of the k-th.
constexpr unsigned vector_of(unsigned matrix, unsigned k) { return (matrix & ~3u) | ((matrix + k) & 3); }
// Which lane of the vector `reg` the single `one` is; 4 when it is none of them.
constexpr unsigned lane_of(unsigned one, unsigned reg, unsigned n) {
    const Elements v = elements(reg, n), s = elements(one, 1);
    for (unsigned i = 0; i < n; ++i) if (v.e[i] == s.e[0]) return i;
    return 4;
}

// ---------------------------------------------------------------------------------------------------- the registers in the context. The lanes that a shorter vector does not have are 0
inline Lanes get(const AllegrexContext& ctx, unsigned a) { return Lanes{ctx.v[a], 0, 0, 0}; }
inline Lanes get(const AllegrexContext& ctx, unsigned a, unsigned b) { return Lanes{ctx.v[a], ctx.v[b], 0, 0}; }
inline Lanes get(const AllegrexContext& ctx, unsigned a, unsigned b, unsigned c) { return Lanes{ctx.v[a], ctx.v[b], ctx.v[c], 0}; }
inline Lanes get(const AllegrexContext& ctx, unsigned a, unsigned b, unsigned c, unsigned d) {
    if (b == a + 1 && c == a + 2 && d == a + 3) { Lanes v; std::memcpy(&v, ctx.v + a, sizeof v); return v; }
    return Lanes{ctx.v[a], ctx.v[b], ctx.v[c], ctx.v[d]};
}

// What an operation leaves: its numbers, and the lanes (bits 0 to 3) that stay as they were in the register.
struct Result { Lanes d; uint32_t keep; };
inline void put(AllegrexContext& ctx, const Result& r, unsigned a) { if (!(r.keep & 1)) ctx.v[a] = r.d[0]; }
inline void put(AllegrexContext& ctx, const Result& r, unsigned a, unsigned b) { if (!(r.keep & 1)) ctx.v[a] = r.d[0]; if (!(r.keep & 2)) ctx.v[b] = r.d[1]; }
inline void put(AllegrexContext& ctx, const Result& r, unsigned a, unsigned b, unsigned c) { put(ctx, r, a, b); if (!(r.keep & 4)) ctx.v[c] = r.d[2]; }
inline void put(AllegrexContext& ctx, const Result& r, unsigned a, unsigned b, unsigned c, unsigned d) {
    if (b == a + 1 && c == a + 2 && d == a + 3 && !(r.keep & 15)) { std::memcpy(ctx.v + a, &r.d, sizeof r.d); return; }
    put(ctx, r, a, b, c);
    if (!(r.keep & 8)) ctx.v[d] = r.d[3];
}
// For who only knows the register number when it runs (the interpreter).
inline Lanes get_register(const AllegrexContext& ctx, unsigned reg, unsigned n) {
    const Elements at = elements(reg, n);
    Lanes v = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) v[i] = ctx.v[at.e[i]];
    return v;
}
inline void put_register(AllegrexContext& ctx, const Result& r, unsigned reg, unsigned n) {
    const Elements at = elements(reg, n);
    for (unsigned i = 0; i < n; ++i) if (!(r.keep >> i & 1)) ctx.v[at.e[i]] = r.d[i];
}

}  // namespace nue::legacy::mips::ops::vfpu
