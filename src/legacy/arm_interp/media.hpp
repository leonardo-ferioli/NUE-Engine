// What the ARMv6 added: exclusive loads and stores, and the space of bits 27 to 25 011 with bit 4 set: parallel additions, extension, packing, saturation, dual multiplications.
// Each is one function of nue_legacy/arm/a32/media.h. pc has no meaning in any of them, except where it stands for "nothing is added".
#pragma once
#include "core.hpp"
#include "nue_legacy/arm/a32/media.h"

namespace nue::legacy::arm::interp {

// Bits 27 to 23 are 00011, 11 to 4 are 11111001. Bits 22 and 21 are the size and 20 says load.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::exclusive(uint32_t w) {
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15, m = w & 15, size = w >> 21 & 3;
    const bool load = w >> 20 & 1, pair = size == 1;
    static constexpr uint32_t kBytes[] = {4, 8, 1, 2};
    if ((w >> 8 & 15) != 15 || (load && m != 15) || (!load && m == 15) || n == 15 || d == 15) return undefined(w);
    if (pair && ((load ? d : m) & 1 || (load ? d : m) == 14)) return undefined(w);
    if (!load && (d == n || d == m || (pair && d == m + 1))) return undefined(w);                           // the answer would go into the address or the value
    const uint32_t a = c.r[n];
    if (a & (kBytes[size] - 1)) return stops(A32Stop::BadAlignment, a);
    if (load) {
        switch (size) {
            case 0: c.r[d] = a32_ldrex<kModel, uint32_t>(c, base, a); break;
            case 1: { const uint64_t v = a32_ldrex<kModel, uint64_t>(c, base, a); c.r[d] = uint32_t(v); c.r[d + 1] = uint32_t(v >> 32); break; }
            case 2: c.r[d] = a32_ldrex<kModel, uint8_t>(c, base, a); break;
            default: c.r[d] = a32_ldrex<kModel, uint16_t>(c, base, a); break;
        }
        return Go::On;
    }
    switch (size) {
        case 0: c.r[d] = a32_strex<kModel, uint32_t>(c, base, a, c.r[m]); break;
        case 1: c.r[d] = a32_strex<kModel, uint64_t>(c, base, a, uint64_t(c.r[m + 1]) << 32 | c.r[m]); break;
        case 2: c.r[d] = a32_strex<kModel, uint8_t>(c, base, a, uint8_t(c.r[m])); break;
        default: c.r[d] = a32_strex<kModel, uint16_t>(c, base, a, uint16_t(c.r[m])); break;
    }
    return Go::On;
}

// Bits 24 and 23 are 00: six kinds of six operations.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::parallel(uint32_t w) {
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15, m = w & 15, kind = w >> 20 & 7, lane = w >> 5 & 7;
    if ((w >> 8 & 15) != 15 || n == 15 || d == 15 || m == 15 || !(kind & 3) || lane == 5 || lane == 6) return undefined(w);
    const uint32_t a = c.r[n], b = c.r[m];
    uint32_t& r = c.r[d];
#define NUE_ARM_LANES(name, more) \
    switch (lane) { \
        case 0: r = a32_##name##add16(a, b more); break; \
        case 1: r = a32_##name##asx(a, b more); break; \
        case 2: r = a32_##name##sax(a, b more); break; \
        case 3: r = a32_##name##sub16(a, b more); break; \
        case 4: r = a32_##name##add8(a, b more); break; \
        default: r = a32_##name##sub8(a, b more); break; \
    } \
    return Go::On
#define NUE_ARM_WITH_GE , c.ge
    switch (kind) {
        case 1: NUE_ARM_LANES(s, NUE_ARM_WITH_GE);
        case 2: NUE_ARM_LANES(q, );
        case 3: NUE_ARM_LANES(sh, );
        case 5: NUE_ARM_LANES(u, NUE_ARM_WITH_GE);
        case 6: NUE_ARM_LANES(uq, );
        default: NUE_ARM_LANES(uh, );
    }
#undef NUE_ARM_WITH_GE
#undef NUE_ARM_LANES
}

// Bits 24 and 23 are 01: one operand in parts. Bits 22 to 20 and 7 to 4 say which.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::parts(uint32_t w) {
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15, m = w & 15, kind = w >> 20 & 7, low = w >> 4 & 15, ones = w >> 8 & 15;
    if (d == 15 || m == 15) return undefined(w);
    const uint32_t v = c.r[m];
    // lsl #0 to #31, or asr #1 to #32 with 32 written as 0. Bits 5 and 4 are 01
    const auto turned = [&] { const uint32_t by = w >> 7 & 31; return w >> 6 & 1 ? a32_asr(v, by ? by : 32) : a32_lsl(v, by); };
    if ((low & 3) == 1) {
        if (kind == 0) {                                        // pkhbt, pkhtb
            if (n == 15) return undefined(w);
            c.r[d] = w >> 6 & 1 ? a32_pkhtb(c.r[n], turned()) : a32_pkhbt(c.r[n], turned());
            return Go::On;
        }
        if (!(kind & 2)) return undefined(w);
        const uint32_t bits = w >> 16 & 31;                     // a signed width is written one less than it is
        c.r[d] = kind & 4 ? a32_usat(turned(), bits, c.q) : a32_ssat(turned(), bits + 1, c.q);
        return Go::On;
    }
    if (low == 7) {                                             // extension of the turned register, and an addition unless the place for it says pc
        if (w >> 8 & 3) return undefined(w);
        const uint32_t part = a32_ror(v, (w >> 10 & 3) * 8), added = n == 15 ? 0 : c.r[n];
        switch (kind) {
            case 0: c.r[d] = a32_add_halves(added, a32_sxtb16(part)); break;
            case 2: c.r[d] = added + a32_sxtb(part); break;
            case 3: c.r[d] = added + a32_sxth(part); break;
            case 4: c.r[d] = a32_add_halves(added, a32_uxtb16(part)); break;
            case 6: c.r[d] = added + a32_uxtb(part); break;
            case 7: c.r[d] = added + a32_uxth(part); break;
            default: return undefined(w);
        }
        return Go::On;
    }
    if (ones != 15) return undefined(w);
    if (kind == 0 && low == 11) {
        if (n == 15) return undefined(w);
        c.r[d] = a32_sel(c.r[n], v, c.ge);
    }
    else if (kind == 2 && low == 3) c.r[d] = a32_ssat16(v, n + 1, c.q);
    else if (kind == 6 && low == 3) c.r[d] = a32_usat16(v, n, c.q);
    else if (kind == 3 && low == 3 && n == 15) c.r[d] = a32_rev(v);
    else if (kind == 3 && low == 11 && n == 15) c.r[d] = a32_rev16(v);
    else if (kind == 7 && low == 11 && n == 15) c.r[d] = a32_revsh(v);
    else return undefined(w);
    return Go::On;
}

// Bit 24 is 1: products of halves and upper halves of products. The result goes to bits 19 to 16, what is added is named by 15 to 12, and the second factor by 11 to 8.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::products(uint32_t w) {
    const uint32_t d = w >> 16 & 15, n = w >> 12 & 15, s = w >> 8 & 15, m = w & 15, kind = w >> 20 & 15, low = w >> 4 & 15;
    if (d == 15 || s == 15 || m == 15) return undefined(w);
    const bool turns = low & 2, second = low & 4, alone = n == 15;
    const uint32_t a = c.r[m], b = c.r[s];
    if (kind == 0 && !(low & 8)) {                              // smuad, smusd, smlad, smlsd; bit 5 exchanges the halves of the second factor
        const uint32_t e = a32_ror(b, turns ? 16 : 0);
        if (second) c.r[d] = alone ? a32_smusd(a, e) : a32_smlsd(a, e, c.r[n], c.q);
        else c.r[d] = alone ? a32_smuad(a, e, c.q) : a32_smlad(a, e, c.r[n], c.q);
        return Go::On;
    }
    if (kind == 4 && !(low & 8)) {                              // smlald, smlsld: the low half where what is added stands
        if (alone || d == n) return undefined(w);
        const uint32_t e = a32_ror(b, turns ? 16 : 0);
        const uint64_t sum = uint64_t(c.r[d]) << 32 | c.r[n], r = second ? a32_smlsld(a, e, sum) : a32_smlald(a, e, sum);
        c.r[n] = uint32_t(r);
        c.r[d] = uint32_t(r >> 32);
        return Go::On;
    }
    if (kind == 5) {                                            // smmul, smmla, smmls; bit 5 rounds
        const uint32_t round = turns ? 0x80000000 : 0;
        if ((low & 13) == 1) { c.r[d] = alone ? a32_smmul(a, b, round) : a32_smmla(a, b, c.r[n], round); return Go::On; }
        if ((low & 13) == 13 && !alone) { c.r[d] = a32_smmls(a, b, c.r[n], round); return Go::On; }
        return undefined(w);
    }
    if (kind == 8 && low == 1) {                                // usad8, usada8
        c.r[d] = (alone ? 0 : c.r[n]) + a32_usad8(a, b);
        return Go::On;
    }
    return undefined(w);
}

template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::media(uint32_t w) {
    if (w >> 24 & 1) return products(w);
    return w >> 23 & 1 ? parts(w) : parallel(w);
}

}  // namespace nue::legacy::arm::interp
