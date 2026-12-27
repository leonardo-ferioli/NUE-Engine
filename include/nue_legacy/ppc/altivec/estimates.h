// The four estimates of the vector unit, bit by bit as the processor gives them (option exact_estimates). Part of altivec.h.
//
// Each reads a table of short lines: the value where a piece begins, and how much it changes per step. The lines and the rounding are those that rexglue-sdk
// (BSD-3-Clause: src/legacy/ppc/licenses) found on an Xbox 360, whose three cores are the Cell's; the lines of vrefp and vrsqrtefp are also the ones of fres and frsqrte
// on the 750 family (float.h). Everything is integers, or arithmetic without rounding, so the mode of the host does not matter.
//
// The vector code does ordinary operands. When a lane has another one, ppc_v<name>_of does all four: zeros, infinities, NaNs, negative numbers, and without VSCR[NJ]
// denormal numbers, whose estimates are those of their value.
#pragma once
#include "nue_legacy/ppc/altivec/lanes.h"
#include "nue_legacy/ppc/float.h"

namespace nue::legacy::ppc {

inline constexpr PPCEstimate kPpcVLog[16] = {{0, 12},   {1536, 10},  {2816, 10},  {4096, 9},   {5248, 9},  {6400, 9},  {7552, 8},  {8576, 8},
                                             {9600, 8}, {10623, 7},  {11519, 7},  {12415, 7},  {13310, 6}, {14078, 6}, {14846, 6}, {15614, 6}};
inline constexpr PPCEstimate kPpcVExp[16] = {{6, 6},    {774, 6},    {1542, 6},   {2310, 6},   {3079, 7},  {3975, 7},  {4871, 7},  {5760, 8},
                                             {6784, 8}, {7808, 8},   {8840, 9},   {9992, 9},   {11144, 9}, {12296, 10}, {13576, 10}, {14856, 12}};

inline uint32_t ppc_vbits(float v) { uint32_t w; std::memcpy(&w, &v, sizeof w); return w; }
inline bool ppc_vsingle_nan(uint32_t w) { return (w & 0x7FFFFFFFu) > 0x7F800000u; }

// The lines of four lanes. `at` is smaller than the table.
struct PPCVLines { PPCLanesU32 start, slope; };
[[gnu::always_inline]] inline PPCVLines ppc_vlines(const PPCEstimate* table, PPCLanesU32 at) {
    const PPCEstimate &a = table[at[0]], &b = table[at[1]], &c = table[at[2]], &d = table[at[3]];
    return {PPCLanesU32{a.start, b.start, c.start, d.start}, PPCLanesU32{a.slope, b.slope, c.slope, d.slope}};
}
// A number apart: its exponent as it is in the format, also below 1, and its fraction. Not for 0.
struct PPCVNumber { int exponent; uint32_t fraction; };
inline PPCVNumber ppc_vnumber(uint32_t w) {
    const uint32_t fraction = w & 0x007FFFFFu;
    if (w & 0x7F800000u) return {int(w >> 23 & 0xFF), fraction};
    const int up = __builtin_clz(fraction) - 8;
    return {1 - up, fraction << up & 0x007FFFFFu};
}
template <uint32_t (*Of)(uint32_t, bool)> [[gnu::noinline, gnu::cold]] PPCVec ppc_vone_by_one(PPCVec b, uint32_t vscr) {
    PPCLanesU32 r = b.u32();
    for (int n = 0; n < 4; ++n) r[n] = Of(r[n], vscr & kPpcNonJava);
    return r;
}

// ---- 1 / b
inline uint32_t ppc_vrefp_of(uint32_t b, bool flush) {
    const uint32_t sign = b & 0x80000000u, size = b ^ sign;
    if (ppc_vsingle_nan(b)) return b | 0x00400000u;
    if (size == 0x7F800000u) return sign;
    if (size == 0 || (flush && size < 0x00800000u)) return sign | 0x7F800000u;
    if (size == 0x7E800000u) return sign | 0x00800000u;                 // 2^126, whose inverse is an ordinary number: the estimate just below it is not
    const PPCVNumber x = ppc_vnumber(size);
    const PPCEstimate& line = kPpcFres750[x.fraction >> 18];
    const uint32_t fraction = line.start - line.slope * (x.fraction >> 9 & 0x1FF);
    const int exponent = 253 - x.exponent;
    if (exponent >= 255) return sign | 0x7F800000u;
    if (exponent > 0) return sign | uint32_t(exponent) << 23 | fraction;
    if (flush) return sign;
    const int down = 1 - exponent;                                      // a denormal result, rounded to the nearest
    const uint32_t all = fraction | 0x00800000u, kept = all >> down, rest = all & ((1u << down) - 1), half = 1u << (down - 1);
    return sign | (kept + (rest > half || (rest == half && (kept & 1))));
}
inline PPCVec ppc_vrefp(uint32_t vscr, PPCVec b) {
    const PPCLanesU32 x = b.u32();
    if (ppc_vany((x >> 23 & 0xFF) - 1 > 251u)) [[unlikely]] return ppc_vone_by_one<&ppc_vrefp_of>(b, vscr);
    const PPCVLines line = ppc_vlines(kPpcFres750, x >> 18 & 31);
    return ((253u << 23) - (x & 0xFF800000u)) | (line.start - line.slope * (x >> 9 & 0x1FF));
}

// ---- 1 / sqrt(b)
inline uint32_t ppc_vrsqrtefp_of(uint32_t b, bool flush) {
    const uint32_t sign = b & 0x80000000u, size = b ^ sign;
    if (ppc_vsingle_nan(b)) return b | 0x00400000u;
    if (size == 0 || (flush && size < 0x00800000u)) return sign | 0x7F800000u;
    if (sign) return 0x7FC00000u;
    if (size == 0x7F800000u) return 0;
    const PPCVNumber x = ppc_vnumber(size);
    const PPCEstimate& line = kPpcFrsqrte750[uint32_t(x.exponent & 1) << 4 | x.fraction >> 19];
    const uint32_t less = line.slope * (x.fraction >> 9 & 0x3FF);
    return (uint32_t(380 - x.exponent) >> 1 << 23) | ((line.start >> 3) - ((less + 1 + (less >> 2 & 1)) >> 2));
}
inline PPCVec ppc_vrsqrtefp(uint32_t vscr, PPCVec b) {
    const PPCLanesU32 x = b.u32();
    if (ppc_vany(x - 0x00800000u >= 0x7F000000u)) [[unlikely]] return ppc_vone_by_one<&ppc_vrsqrtefp_of>(b, vscr);
    const PPCVLines line = ppc_vlines(kPpcFrsqrte750, x >> 19 & 31);
    const PPCLanesU32 less = line.slope * (x >> 9 & 0x3FF);
    return ((380u - (x >> 23)) >> 1 << 23) | ((line.start >> 3) - ((less + 1 + (less >> 2 & 1)) >> 2));
}

// ---- the logarithm to the base 2, with 11 bits behind the point
inline uint32_t ppc_vlogefp_of(uint32_t b, bool flush) {
    const uint32_t size = b & 0x7FFFFFFFu;
    if (ppc_vsingle_nan(b)) return b | 0x00400000u;
    if (size == 0 || (flush && size < 0x00800000u)) return 0xFF800000u;
    if (b != size) return 0x7FC00000u;
    if (size == 0x7F800000u) return b;
    const PPCVNumber x = ppc_vnumber(size);
    const PPCEstimate& line = kPpcVLog[x.fraction >> 19];
    const int32_t fixed = (x.exponent - 127) * 2048 + int32_t((line.start + line.slope * (x.fraction >> 12 & 0x7F)) >> 3);
    return ppc_vbits(float(fixed) * 0x1p-11f);
}
inline PPCVec ppc_vlogefp(uint32_t vscr, PPCVec b) {
    const PPCLanesU32 x = b.u32();
    if (ppc_vany(x - 0x00800000u >= 0x7F000000u)) [[unlikely]] return ppc_vone_by_one<&ppc_vlogefp_of>(b, vscr);
    const PPCVLines line = ppc_vlines(kPpcVLog, x >> 19 & 15);
    const PPCLanesU32 fixed = (x >> 12 & 0x7F800) - (127u << 11) + ((line.start + line.slope * (x >> 12 & 0x7F)) >> 3);
    return __builtin_convertvector((PPCLanesS32)fixed, PPCLanesF32) * 0x1p-11f;
}

// ---- 2 to the power of b, from 11 bits behind its point. Never denormal: what would be is 0, with and without NJ.
inline uint32_t ppc_vexptefp_of(uint32_t b, bool) {
    const uint32_t exponent = b >> 23 & 0xFF;
    if (ppc_vsingle_nan(b)) return b | 0x00400000u;
    if (exponent == 0) return 0x3F800000u;
    if (exponent > 133) return b >> 31 ? 0 : 0x7F800000u;               // 128 and more, or -128 and less
    float x;
    std::memcpy(&x, &b, sizeof x);
    const int32_t fixed = int32_t(x * 0x1p15f) >> 4;
    const PPCEstimate& line = kPpcVExp[fixed >> 7 & 15];
    const int32_t result = (fixed >> 11) + 127;
    return result < 1 ? 0 : uint32_t(result) << 23 | ((line.start + line.slope * uint32_t(fixed & 0x7F)) << 9 & 0x007FF000u);
}
inline PPCVec ppc_vexptefp(uint32_t vscr, PPCVec b) {
    if (ppc_vany((b.u32() & 0x7FFFFFFFu) - 0x00800000u >= 0x427C0000u)) [[unlikely]] return ppc_vone_by_one<&ppc_vexptefp_of>(b, vscr);       // up to 126
    const PPCLanesS32 fixed = __builtin_convertvector(b.f32() * 0x1p15f, PPCLanesS32) >> 4;
    const PPCVLines line = ppc_vlines(kPpcVExp, (PPCLanesU32)fixed >> 7 & 15);
    return ((PPCLanesU32)((fixed >> 11) + 127) << 23) | ((line.start + line.slope * ((PPCLanesU32)fixed & 0x7F)) << 9 & 0x007FF000u);
}

// ---- exact_estimates = false: the numbers themselves, as well as the host has them, in the vector unit's mode
inline PPCVec ppc_vquick_refp(PPCVec b) { return 1.0f / b.f32(); }
inline PPCVec ppc_vquick_rsqrtefp(PPCVec b) { return 1.0f / (PPCLanesF32)simde_mm_sqrt_ps(b.f()); }
inline PPCVec ppc_vquick_logefp(PPCVec b) {
    PPCLanesF32 r = b.f32();
    r += 0.0f;                                                          // a denormal number becomes 0 while the host makes it so: the library does not ask
    for (int n = 0; n < 4; ++n) r[n] = std::log2(r[n]);
    return r;
}
inline PPCVec ppc_vquick_exptefp(PPCVec b) {
    PPCLanesF32 r = b.f32();
    for (int n = 0; n < 4; ++n) r[n] = std::exp2(r[n]);
    return r;
}

}  // namespace nue::legacy::ppc
