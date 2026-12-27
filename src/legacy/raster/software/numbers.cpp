#include "numbers.hpp"

#include <cmath>
#include <cstring>
#include <limits>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

double log2_of(double x) {
    if (std::isnan(x) || x < 0) return std::numeric_limits<double>::quiet_NaN();
    if (x == 0) return -std::numeric_limits<double>::infinity();
    if (std::isinf(x)) return x;
    int exponent = 0;
    double part = std::frexp(x, &exponent);                        // x = part * 2^exponent, part from 1/2 to 1
    if (part < 0.70710678118654752) { part *= 2; --exponent; }     // part from sqrt(1/2) to sqrt(2): a power of two gives exactly its exponent
    const double s = (part - 1) / (part + 1), square = s * s;      // ln(part) = 2 * (s + s^3 / 3 + s^5 / 5 + ...), and |s| < 0.172
    double sum = 0;
    for (int n = 25; n >= 1; n -= 2) sum = sum * square + 1.0 / n;
    return exponent + 2 * s * sum * 1.4426950408889634074;         // 1 / ln 2
}

double exp2_of(double x) {
    if (std::isnan(x)) return x;
    if (x > 2000) return std::numeric_limits<double>::infinity();
    if (x < -2000) return 0;
    const double steps = std::floor(x + 0.5);
    const double r = (x - steps) * 0.69314718055994530942;         // e^r, |r| < 0.35, as 1 + r / 1 * (1 + r / 2 * (1 + ...))
    double sum = 1;
    for (int k = 14; k >= 1; --k) sum = 1 + sum * r / k;
    return std::ldexp(sum, int(steps));
}

float log2_float(float x) { return float(log2_of(x)); }

float exp2_float(float x) {
    if (x >= 128) return std::numeric_limits<float>::infinity();   // so that no number too large for a float is turned into one
    return float(exp2_of(x));
}

uint32_t whole(float value) {
    if (!(value > 0)) return 0;
    const double nearest = std::nearbyint(double(value));
    return nearest >= 4294967295.0 ? 0xFFFFFFFFu : uint32_t(nearest);
}

uint16_t to_half(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, 4);
    const uint32_t sign = bits >> 16 & 0x8000u, size = bits & 0x7FFFFFFFu;
    if (size > 0x7F800000u) return 0x7E00u;
    if (size >= 0x477FF000u) return uint16_t(sign | 0x7C00u);      // 65520 and more: infinity
    if (size < 0x38800000u) {                                      // less than 2^-14: whole steps of 2^-24
        const double steps = std::nearbyint(std::fabs(double(value)) * 16777216.0);
        return uint16_t(sign | uint32_t(steps));
    }
    const uint32_t moved = size - 0x38000000u;                     // the exponent counts from 15, not from 127
    return uint16_t(sign | (moved + 0x0FFFu + (moved >> 13 & 1u)) >> 13);
}

float from_half(uint16_t bits) {
    const uint32_t exponent = bits >> 10 & 31u, part = bits & 0x3FFu;
    float value;
    if (exponent == 31) value = part ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
    else if (exponent == 0) value = float(part) * (1.0f / 16777216.0f);
    else {
        const uint32_t wide = (exponent + 112u) << 23 | part << 13;
        std::memcpy(&value, &wide, 4);
    }
    return (bits & 0x8000u) ? -value : value;
}

}  // namespace nue::legacy::raster::software
