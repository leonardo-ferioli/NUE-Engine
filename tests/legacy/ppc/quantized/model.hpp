// What a quantised load or store does with one value, written from the definitions: GQR gives a type and a power of two; a store clamps and cuts. What the definitions
// leave open was measured by Andrew Church's test on a Wii U (ppc750cl.s): a NaN is stored as the limit on the side of its sign, and a float too small for an ordinary
// single as 0 with its sign.
#pragma once
#include "float/soft.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace nue::legacy::ppc::test {

inline uint32_t load_gqr(uint32_t type, uint32_t scale) { return type << 16 | (scale & 63) << 24; }
inline uint32_t store_gqr(uint32_t type, uint32_t scale) { return type | (scale & 63) << 8; }
inline uint32_t value_bytes(uint32_t type) { return type == 4 || type == 6 ? 1 : type == 5 || type == 7 ? 2 : 4; }
inline int signed_scale(uint32_t scale) { scale &= 63; return scale < 32 ? int(scale) : int(scale) - 64; }

inline uint64_t double_bits(double v) { uint64_t d; std::memcpy(&d, &v, sizeof d); return d; }
inline double double_of(uint64_t d) { double v; std::memcpy(&v, &d, sizeof v); return v; }

// The double with the value of a single, or with the bits of its NaN.
inline uint64_t widened(uint32_t w) {
    const uint64_t sign = uint64_t(w >> 31) << 63, fraction = w & 0x7FFFFF;
    const uint32_t e = w >> 23 & 0xFF;
    if (e == 255) return sign | kInfinity | fraction << 29;
    if (e) return sign | uint64_t(e + 896) << 52 | fraction << 29;
    return sign | double_bits(std::ldexp(double(fraction), -149));
}
inline uint64_t model_load(uint32_t type, uint32_t scale, uint32_t raw) {
    int64_t n = 0;
    switch (type) {
        case 4: n = raw & 0xFF; break;
        case 5: n = raw & 0xFFFF; break;
        case 6: n = int64_t(raw & 0xFF) - (raw & 0x80 ? 0x100 : 0); break;
        case 7: n = int64_t(raw & 0xFFFF) - (raw & 0x8000 ? 0x10000 : 0); break;
        default: return widened(raw);
    }
    return double_bits(std::ldexp(double(n), -signed_scale(scale)));
}
inline uint32_t model_store(uint32_t type, uint32_t scale, uint64_t d) {
    if (value_bytes(type) == 4) {                                       // sign, the highest bit of the exponent, and the bits 5 to 34
        if ((d >> 52 & 0x7FF) < 897) return uint32_t(d >> 63) << 31;
        return uint32_t(d >> 62) << 30 | (uint32_t(d >> 29) & 0x3FFFFFFF);
    }
    const bool is_signed = type >= 6;
    const int64_t bits = value_bytes(type) * 8, low = is_signed ? -(int64_t(1) << (bits - 1)) : 0, high = (int64_t(1) << (is_signed ? bits - 1 : bits)) - 1;
    const uint32_t mask = bits == 8 ? 0xFF : 0xFFFF;
    if (is_nan(d)) return uint32_t(d >> 63 ? low : high) & mask;
    const double v = std::ldexp(double_of(d), signed_scale(scale));
    return uint32_t(v >= double(high) ? high : v <= double(low) ? low : int64_t(std::trunc(v))) & mask;
}

}  // namespace nue::legacy::ppc::test
