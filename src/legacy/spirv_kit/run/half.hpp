// Floats of 16 bits.
#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace nue::legacy::spirv::detail {

inline uint32_t to_half(uint32_t bits) {                      // to the nearest, the even one of two
    const uint32_t sign = bits >> 16 & 0x8000, size = bits & 0x7fffffff;
    if (size > 0x7f800000) return sign | 0x7e00 | (size >> 13 & 0x3ff);
    if (size >= 0x477ff000) return sign | 0x7c00;             // 65520 lies half way to a number that there is not
    if (size < 0x38800000) return sign | uint32_t(std::nearbyint(std::bit_cast<float>(size) * 16777216.0f));      // denormal: multiples of 2^-24
    const uint32_t v = size - (112u << 23), rest = v & 0x1fff;
    return sign | ((v >> 13) + (rest > 0x1000 || (rest == 0x1000 && (v >> 13 & 1)) ? 1 : 0));
}

inline uint32_t from_half(uint32_t half) {
    const uint32_t sign = (half & 0x8000) << 16, exponent = half >> 10 & 31, mantissa = half & 0x3ff;
    if (exponent == 31) return sign | 0x7f800000 | mantissa << 13;
    if (exponent == 0) return sign | std::bit_cast<uint32_t>(float(mantissa) / 16777216.0f);
    return sign | (exponent + 112) << 23 | mantissa << 13;
}

}  // namespace nue::legacy::spirv::detail
