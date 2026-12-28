// Multiplications of whole registers, and what the ARMv5TE added: halves of registers and additions that stop at the ends of the range. With s a multiplication sets N and Z; C stays
// as it was, where the ARM7TDMI leaves a value that ARM calls meaningless.
#pragma once
#include "core.hpp"

namespace nue::legacy::arm::interp {

// Bits 27 to 24 are 0, 7 to 4 are 1001. The result, or its high half, goes to bits 19 to 16; what is added, or the low half, is named by 15 to 12.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::multiply(uint32_t w) {
    const uint32_t d = w >> 16 & 15, n = w >> 12 & 15, s = w >> 8 & 15, m = w & 15, kind = w >> 21 & 7;
    const bool sets = w >> 20 & 1, wide = kind >= 2;
    if (d == 15 || s == 15 || m == 15 || (kind && n == 15)) return undefined(w);
    if (kStrict && ((!kind && n) || (wide && d == n))) return undefined(w);
    const uint32_t a = c.r[m], b = c.r[s];
    if (!wide) {                                                // mul, mla
        const uint32_t r = a * b + (kind ? c.r[n] : 0);
        c.r[d] = r;
        if (sets) { c.n = r >> 31; c.z = r == 0; }
        time_multiply(int32_t(kind));
        return Go::On;
    }
    if (kind == 2) {
        if constexpr (kArch >= 6) {
            if (sets) return undefined(w);
            const uint64_t r = a32_umaal(a, b, c.r[n], c.r[d]);
            c.r[n] = uint32_t(r);
            c.r[d] = uint32_t(r >> 32);
            return Go::On;
        }
        return undefined(w);
    }
    if (kind == 3) return undefined(w);                         // mls came later
    uint64_t r = kind & 2 ? uint64_t(int64_t(int32_t(a)) * int32_t(b)) : uint64_t(a) * b;                    // smull, smlal: signed
    if (kind & 1) r += uint64_t(c.r[d]) << 32 | c.r[n];
    c.r[n] = uint32_t(r);
    c.r[d] = uint32_t(r >> 32);
    if (sets) { c.n = uint32_t(r >> 63); c.z = r == 0; }
    time_multiply(kind & 1 ? 2 : 1);
    return Go::On;
}

// Bits 27 to 23 are 00010, bit 7 is 1 and bit 4 is 0. x, bit 5, picks the half of rm, and y, bit 6, that of rs. The product fits; only the addition behind it can overflow, and then
// the sticky flag remembers.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::halves(uint32_t w) {
    const uint32_t d = w >> 16 & 15, n = w >> 12 & 15, s = w >> 8 & 15, m = w & 15, kind = w >> 21 & 3;
    const bool x = w >> 5 & 1, y = w >> 6 & 1, alone = kind == 3 || (kind == 1 && x);                        // alone: nothing is added, and the field for it is 0
    if (d == 15 || s == 15 || m == 15 || n == 15 || (alone && n)) return undefined(w);
    const uint32_t a = c.r[m], b = c.r[s];
    const int32_t first = x ? a32_high(a) : a32_low(a), second = y ? a32_high(b) : a32_low(b);
    switch (kind) {
        case 0: c.r[d] = a32_accumulate(first * second, c.r[n], c.q); break;                                  // smla
        case 1: {                                                                                             // smlaw, smulw: 32 by 16 bits, of which the upper 32 count
            const int32_t product = a32_mulw(a, second);
            c.r[d] = x ? uint32_t(product) : a32_accumulate(product, c.r[n], c.q);
            break;
        }
        case 2: {                                                                                             // smlal
            if (d == n) return undefined(w);
            const uint64_t r = (uint64_t(c.r[d]) << 32 | c.r[n]) + uint64_t(int64_t(first * second));
            c.r[n] = uint32_t(r);
            c.r[d] = uint32_t(r >> 32);
            break;
        }
        default: c.r[d] = uint32_t(first * second); break;                                                    // smul
    }
    return Go::On;
}

// qadd, qsub, qdadd, qdsub: rm and rn, of which the last two double rn first.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::saturate(uint32_t w) {
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15, m = w & 15;
    if (n == 15 || d == 15 || m == 15 || (w >> 8 & 15)) return undefined(w);
    switch (w >> 21 & 3) {
        case 0: c.r[d] = a32_qadd(c.r[m], c.r[n], c.q); break;
        case 1: c.r[d] = a32_qsub(c.r[m], c.r[n], c.q); break;
        case 2: c.r[d] = a32_qdadd(c.r[m], c.r[n], c.q); break;
        default: c.r[d] = a32_qdsub(c.r[m], c.r[n], c.q); break;
    }
    return Go::On;
}

}  // namespace nue::legacy::arm::interp
