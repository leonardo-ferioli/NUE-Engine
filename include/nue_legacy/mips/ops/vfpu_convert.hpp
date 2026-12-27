// Conversions of the vector unit: between singles and whole numbers with a scale, half floats, packing and unpacking of bytes and halves, colours, and the instructions that take a number apart.
// A lane that holds a whole number holds its 32 bits; prefixes and clamps treat them as if they were a single.
#pragma once

#include "nue_legacy/mips/ops/vfpu_arithmetic.hpp"

#include <cmath>

namespace nue::legacy::mips::ops::vfpu {

// ---------------------------------------------------------------------------------------------------- whole numbers
// x * 2^scale, 0: rounded to the nearest and even one (vf2in), 1: towards zero (vf2iz), 2: up (vf2iu), 3: down (vf2id). Out of range: the nearest end; a NaN: the upper end.
inline uint32_t to_whole(float x, unsigned scale, unsigned mode) {
    if (is_nan(bits(x))) return 0x7FFFFFFFu;
    const double v = double(x) * double(1u << scale);                                  // exact
    if (v >= 2147483647.0) return 0x7FFFFFFFu;
    if (v <= -2147483648.0) return 0x80000000u;
    const double low = std::floor(v), part = v - low;                                  // exact: v has 24 bits
    int64_t whole = int64_t(low);
    switch (mode) {
    case 0: if (part > 0.5 || (part == 0.5 && (whole & 1))) ++whole; break;
    case 1: if (part > 0 && v < 0) ++whole; break;
    case 2: if (part > 0) ++whole; break;
    default: break;
    }
    return uint32_t(int32_t(whole));
}
inline Result vf2i(unsigned n, unsigned mode, unsigned scale, Lanes s, Prefix p = {}) {
    s = source(s, n, p.s);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) d[i] = number(to_whole(s[i], scale, mode));
    return masked(d, p.d);
}
inline Result vi2f(unsigned n, unsigned scale, Lanes s, Prefix p = {}) {
    s = source(s, n, p.s);
    const float unit = 1.0f / float(1u << scale);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) { const float whole = float(int32_t(bits(s[i]))); d[i] = whole * unit; }
    return finish(d, n, p.d);
}

// ---------------------------------------------------------------------------------------------------- half floats
// Neither way has small numbers without a leading 1: they are 0. A NaN keeps the low ten bits of its fraction where they are. To a half the fraction is cut off, not rounded.
inline uint32_t half_to_single(uint32_t h) {
    const uint32_t sign = (h & 0x8000) << 16, exponent = h >> 10 & 31, fraction = h & 0x3FF;
    if (exponent == 0) return sign;
    if (exponent == 31) return sign | kInfinity | fraction;
    return sign | (exponent + 112) << 23 | fraction << 13;
}
inline uint32_t single_to_half(uint32_t b) {
    const uint32_t sign = b >> 16 & 0x8000, exponent = b >> 23 & 255, fraction = b & 0x7FFFFF;
    if (exponent == 255) return sign | 0x7C00 | (fraction & 0x3FF);
    if (exponent < 113) return sign;
    if (exponent > 142) return sign | 0x7C00;
    return sign | (exponent - 112) << 10 | fraction >> 13;
}
inline Result vh2f(unsigned n, Lanes s, Prefix p = {}) {                                // n lanes to 2n
    s = source(s, n, p.s);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < 2 * n; ++i) d[i] = number(half_to_single(bits(s[i / 2]) >> 16 * (i & 1) & 0xFFFF));
    return finish(d, 2 * n, p.d);
}
inline Result vf2h(unsigned n, Lanes s, Prefix p = {}) {                                // n lanes to n / 2
    s = source(s, 4, p.s);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n / 2; ++i) d[i] = number(single_to_half(bits(s[2 * i])) | single_to_half(bits(s[2 * i + 1])) << 16);
    return finish(d, n / 2, p.d);
}
inline Result viim(int32_t whole, Prefix p = {}) { return one_lane(float(whole), p.d); }
inline Result vfim(uint32_t half, Prefix p = {}) { return one_lane(number(half_to_single(half)), p.d); }

// ---------------------------------------------------------------------------------------------------- bytes and halves <-> whole numbers in the upper bits of a word
inline Result vuc2ifs(Lanes s, Prefix p = {}) {                                         // the byte four times over, one bit down: 255 becomes the largest number
    s = source(s, 1, p.s);
    const uint32_t w = bits(s[0]);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < 4; ++i) d[i] = number((w >> 8 * i & 0xFF) * 0x01010101u >> 1);
    return finish(d, 4, p.d);
}
inline Result vc2i(Lanes s, Prefix p = {}) {
    s = source(s, 1, p.s);
    const uint32_t w = bits(s[0]);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < 4; ++i) d[i] = number((w >> 8 * i & 0xFF) << 24);
    return finish(d, 4, p.d);
}
inline Result halves_to_whole(unsigned n, unsigned by, Lanes s, Prefix p) {
    s = source(s, n, p.s);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < 2 * n; ++i) d[i] = number((bits(s[i / 2]) >> 16 * (i & 1) & 0xFFFF) << by);
    return finish(d, 2 * n, p.d);
}
inline Result vus2i(unsigned n, Lanes s, Prefix p = {}) { return halves_to_whole(n, 15, s, p); }
inline Result vs2i(unsigned n, Lanes s, Prefix p = {}) { return halves_to_whole(n, 16, s, p); }

// Back again. The unsigned forms take a negative number for 0.
inline uint32_t positive(float v) { return bits(v) >> 31 ? 0 : bits(v); }
inline Result vi2uc(Lanes s, Prefix p = {}) {
    s = source(s, 4, p.s);
    uint32_t w = 0;
    for (unsigned i = 0; i < 4; ++i) w |= positive(s[i]) >> 23 << 8 * i;
    return one_lane(number(w), p.d);
}
inline Result vi2c(Lanes s, Prefix p = {}) {
    s = source(s, 4, p.s);
    uint32_t w = 0;
    for (unsigned i = 0; i < 4; ++i) w |= bits(s[i]) >> 24 << 8 * i;
    return one_lane(number(w), p.d);
}
inline Result vi2us(unsigned n, Lanes s, Prefix p = {}) {                               // n lanes to n / 2
    s = source(s, 4, p.s);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n / 2; ++i) d[i] = number(positive(s[2 * i]) >> 15 | positive(s[2 * i + 1]) >> 15 << 16);
    return finish(d, n / 2, p.d);
}
inline Result vi2s(unsigned n, Lanes s, Prefix p = {}) {
    s = source(s, 4, p.s);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n / 2; ++i) d[i] = number(bits(s[2 * i]) >> 16 | (bits(s[2 * i + 1]) & 0xFFFF0000u));
    return finish(d, n / 2, p.d);
}

// Four colours of 8 bits a part (red in the lowest byte) to four of 16 bits, two in a lane.
enum class Colour : unsigned { c4444 = 1, c5551 = 2, c5650 = 3 };
inline uint32_t to_colour(Colour form, uint32_t c) {
    const uint32_t r = c & 0xFF, g = c >> 8 & 0xFF, b = c >> 16 & 0xFF, a = c >> 24;
    switch (form) {
    case Colour::c4444: return r >> 4 | g >> 4 << 4 | b >> 4 << 8 | a >> 4 << 12;
    case Colour::c5551: return r >> 3 | g >> 3 << 5 | b >> 3 << 10 | a >> 7 << 15;
    default: return r >> 3 | g >> 2 << 5 | b >> 3 << 11;
    }
}
inline Result colours(Colour form, Lanes s, Prefix p) {
    s = source(s, 4, p.s);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < 2; ++i) d[i] = number(to_colour(form, bits(s[2 * i])) | to_colour(form, bits(s[2 * i + 1])) << 16);
    return finish(d, 2, p.d);
}
inline Result vt4444(Lanes s, Prefix p = {}) { return colours(Colour::c4444, s, p); }
inline Result vt5551(Lanes s, Prefix p = {}) { return colours(Colour::c5551, s, p); }
inline Result vt5650(Lanes s, Prefix p = {}) { return colours(Colour::c5650, s, p); }

// ---------------------------------------------------------------------------------------------------- the parts of a number, singles only
// The exponent as a number: minus infinity for 0 and below the normal numbers, infinity and NaN for themselves.
inline Result vlgb(Lanes s, Prefix p = {}) {
    s = source(s, 1, p.s);
    const uint32_t exponent = bits(s[0]) >> 23 & 255;
    if (exponent == 0) s[0] = number(kSign | kInfinity);
    else if (exponent != 255) s[0] = float(int(exponent) - 127);
    return finish(without(s, beyond(1, p.s)), 1, p.d);
}
// The number with exponent 0: from 1 to 2, without its sign.
inline Result vsbz(Lanes s, Prefix p = {}) {
    s = source(s, 1, p.s);
    const uint32_t b = bits(s[0]);
    if (!is_nan(b) && (b & kInfinity)) s[0] = number(kOne | (b & 0x7FFFFF));
    return finish(s, 1, p.d);
}
// The number with the exponent that the whole number in t says.
inline Result vsbn(Lanes s, Lanes t, Prefix p = {}) {
    s = source(s, 1, p.s);
    t = source(t, 1, p.t);
    const uint32_t b = bits(s[0]), exponent = b & kInfinity;
    if (exponent && exponent != kInfinity) s[0] = number((b & ~kInfinity) | ((127 + bits(t[0])) & 255) << 23);
    return finish(s, 1, p.d);
}
// The number with another exponent, `exponent` as the field holds it, and the same value as far as its 23 bits of fraction go: they move the other way, and what goes over the top is lost. So it wraps around at a power of 2.
inline Result vwbn(Lanes s, uint32_t exponent, Prefix p = {}) {
    s = source(s, 1, p.s);
    const uint32_t b = bits(s[0]), now = b >> 23 & 255;
    uint32_t out;
    if (now == 0 || now == 255) {
        out = b | exponent << 23;
    } else {
        uint32_t m = (b & 0x7FFFFF) | 0x800000;
        m = exponent > now ? m >> ((exponent - now) & 15) : m << ((now - exponent) & 15);
        out = (b & kSign) | (m & 0x7FFFFF) | exponent << 23;
    }
    s[0] = number(out);
    return finish(without(s, beyond(1, p.s)), 1, p.d);
}

}  // namespace nue::legacy::mips::ops::vfpu
