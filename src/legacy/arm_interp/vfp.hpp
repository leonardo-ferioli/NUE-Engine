// VFPv2, coprocessors 10 (single) and 11 (double) of the ARM11. The arithmetic is nue_legacy/arm/a32/vfp.h; the host has to be in the guest's floating-point mode, which a32_run sees to.
// A register is four bits and one more: of a single one the lowest of its number, of a double one the highest, which this processor has no register for.
#pragma once
#include "core.hpp"
#include "nue_legacy/arm/a32/vfp.h"

namespace nue::legacy::arm::interp {

inline constexpr uint32_t kNoRegister = ~0u;
constexpr uint32_t vfp_register(uint32_t four, uint32_t one, bool wide) { return !wide ? four << 1 | one : one ? kNoRegister : four; }
constexpr uint32_t vfp_d(uint32_t w, bool wide) { return vfp_register(w >> 12 & 15, w >> 22 & 1, wide); }
constexpr uint32_t vfp_n(uint32_t w, bool wide) { return vfp_register(w >> 16 & 15, w >> 7 & 1, wide); }
constexpr uint32_t vfp_m(uint32_t w, bool wide) { return vfp_register(w & 15, w >> 5 & 1, wide); }

// One operation, or a short vector when FPSCR says so and the destination is outside the first bank. `one`: it has one operand, and the bits of the other are part of its name.
template <int kArch, A32Memory kModel> template <A32Vfp op> Go Core<kArch, kModel>::vfp_operation(uint32_t w, bool one) {
    const bool wide = w >> 8 & 1;
    const uint32_t d = vfp_d(w, wide), m = vfp_m(w, wide), n = one ? d : vfp_n(w, wide);
    if (d == kNoRegister || n == kNoRegister || m == kNoRegister) return undefined(w);
    const auto run = [&](auto* v) {
        if (d >= (wide ? 4u : 8u) && (c.fpscr & kA32ShortVectors)) a32_vfp_vector<op>(v, d, n, m, c.fpscr);
        else v[d] = a32_vfp<op>(v[d], v[n], v[m], c.fpscr);
    };
    if (wide) run(c.d);
    else run(c.s);
    return Go::On;
}

// Bits 27 to 24 are 1110 and bit 4 is 0. Bits 23, 21 and 20 name the operation, together with bit 6.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::vfp_data(uint32_t w) {
    const bool other = w >> 6 & 1;
    switch ((w >> 21 & 4) | (w >> 20 & 3)) {
        case 0: return other ? vfp_operation<A32Vfp::Mls>(w, false) : vfp_operation<A32Vfp::Mla>(w, false);
        case 1: return other ? vfp_operation<A32Vfp::Nmla>(w, false) : vfp_operation<A32Vfp::Nmls>(w, false);
        case 2: return other ? vfp_operation<A32Vfp::Nmul>(w, false) : vfp_operation<A32Vfp::Mul>(w, false);
        case 3: return other ? vfp_operation<A32Vfp::Sub>(w, false) : vfp_operation<A32Vfp::Add>(w, false);
        case 4: return other ? undefined(w) : vfp_operation<A32Vfp::Div>(w, false);
        case 7: return vfp_extension(w);
        default: return undefined(w);                           // fused multiplications came later
    }
}

// Those with one operand. Bits 19 to 16 and bit 7 name them; bit 6 is 1 in all of them (0: a constant, which came later).
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::vfp_extension(uint32_t w) {
    const bool wide = w >> 8 & 1, high = w >> 7 & 1;
    if (!(w >> 6 & 1)) return undefined(w);
    const uint32_t d = vfp_d(w, wide), m = vfp_m(w, wide);
    switch (w >> 16 & 15) {
        case 0: return high ? vfp_operation<A32Vfp::Abs>(w, true) : vfp_operation<A32Vfp::Mov>(w, true);
        case 1: return high ? vfp_operation<A32Vfp::Sqrt>(w, true) : vfp_operation<A32Vfp::Neg>(w, true);
        case 4: case 5: {                                       // vcmp, vcmpe; with 0
            const bool zero = w >> 16 & 1;
            if (d == kNoRegister || (zero ? (w & 0x2F) != 0 : m == kNoRegister)) return undefined(w);
            const auto compare = [&](auto* v) {
                const auto right = zero ? 0 : v[m];
                if (high) a32_vcmpe(v[d], right, c.fpscr);
                else a32_vcmp(v[d], right, c.fpscr);
            };
            if (wide) compare(c.d);
            else compare(c.s);
            return Go::On;
        }
        case 7: {                                               // between the sizes: bit 8 is the operand's
            const uint32_t to = vfp_d(w, !wide);
            if (!high || to == kNoRegister || m == kNoRegister) return undefined(w);
            if (wide) c.s[to] = a32_vcvt_f32(c.d[m], c.fpscr);
            else c.d[to] = a32_vcvt_f64(c.s[m], c.fpscr);
            return Go::On;
        }
        case 8: {                                               // from an integer, which stands in a single register. Bit 7: it has a sign
            if (d == kNoRegister) return undefined(w);
            const uint32_t v = c.sw[vfp_m(w, false)];
            if (wide) c.d[d] = high ? a32_vcvt_from_s32<double>(v, c.fpscr) : a32_vcvt_from_u32<double>(v, c.fpscr);
            else c.s[d] = high ? a32_vcvt_from_s32<float>(v, c.fpscr) : a32_vcvt_from_u32<float>(v, c.fpscr);
            return Go::On;
        }
        case 12: case 13: {                                     // to an integer, without and with a sign. Bit 7: towards zero, and not as FPSCR says
            if (m == kNoRegister) return undefined(w);
            const bool has_sign = w >> 16 & 1;
            const auto convert = [&](auto v) {
                if (high) return has_sign ? a32_vcvt_s32(v, c.fpscr) : a32_vcvt_u32(v, c.fpscr);
                return has_sign ? a32_vcvtr_s32(v, c.fpscr) : a32_vcvtr_u32(v, c.fpscr);
            };
            c.sw[vfp_d(w, false)] = wide ? convert(c.d[m]) : convert(c.s[m]);
            return Go::On;
        }
        default: return undefined(w);
    }
}

// Bits 27 to 24 are 1110 and bit 4 is 1: one word between the two sets of registers, and the status register.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::vfp_transfer(uint32_t w) {
    const uint32_t r = w >> 12 & 15;
    const bool to_core = w >> 20 & 1;
    if ((w & 0x0FFF0FFF) == 0x0EF10A10) {                       // vmrs. r15 stands for the four flags
        if (r == 15) a32_set_nzcv(c, c.fpscr);
        else c.r[r] = c.fpscr;
        return Go::On;
    }
    if (r == 15) return undefined(w);
    if ((w & 0x0FFF0FFF) == 0x0EE10A10) { a32_set_fpscr(c, c.r[r] & kA32FpscrBits); return Go::On; }       // vmsr, and the host's mode with it
    uint32_t word;
    if ((w & 0x0FE00F7F) == 0x0E000A10) word = vfp_n(w, false);
    else if ((w & 0x0FC00FFF) == 0x0E000B10) word = 2 * (w >> 16 & 15) + (w >> 21 & 1);                    // half of a double one: fmdlr, fmdhr and back
    else return undefined(w);
    if (to_core) c.r[r] = c.sw[word];
    else c.sw[word] = c.r[r];
    return Go::On;
}

// Bits 27 to 25 are 110: loads and stores, and two words between the two sets of registers.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::vfp_memory(uint32_t w) {
    const uint32_t n = w >> 16 & 15, words = w & 0xFF;
    const bool pre = w >> 24 & 1, up = w >> 23 & 1, moves = w >> 21 & 1, load = w >> 20 & 1, wide = w >> 8 & 1;
    if ((w & 0x0FE00000) == 0x0C400000) {
        const uint32_t r = w >> 12 & 15, m = vfp_m(w, wide), word = wide ? 2 * m : m;
        if ((w & 0xD0) != 0x10 || r == 15 || n == 15 || (load && r == n) || m == kNoRegister || (!wide && m == 31)) return undefined(w);
        if (load) { c.r[r] = c.sw[word]; c.r[n] = c.sw[word + 1]; }
        else { c.sw[word] = c.r[r]; c.sw[word + 1] = c.r[n]; }
        return Go::On;
    }
    const uint32_t d = vfp_d(w, wide);
    if (d == kNoRegister) return undefined(w);
    uint32_t word = wide ? 2 * d : d, count, a;
    if (pre && !moves) {                                        // vldr, vstr
        count = wide ? 2 : 1;
        a = up ? reg(n, 8) + words * 4 : reg(n, 8) - words * 4;
    } else {
        // An odd number of words with double registers is the form of the first VFP (fldmx, fstmx), for registers of any content: a word more, which nobody reads.
        const uint32_t registers = wide ? words / 2 : words;
        if (pre == up || !registers || d + registers > (wide ? 16u : 32u) || (n == 15 && moves)) return undefined(w);
        count = wide ? registers * 2 : registers;
        a = up ? reg(n, 8) : reg(n, 8) - words * 4;
        if (moves) c.r[n] = up ? a + words * 4 : a;
    }
    for (; count; --count, ++word, a += 4) {
        if (load) c.sw[word] = ld32(a);
        else st32(a, c.sw[word]);
    }
    return Go::On;
}

}  // namespace nue::legacy::arm::interp
