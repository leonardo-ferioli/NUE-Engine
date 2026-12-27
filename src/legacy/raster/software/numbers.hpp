// Numbers of the CPU device: the same bits on every host. The basic operations of IEEE 754, in an order that the source fixes, are the same everywhere; what the hosts' libraries give for exp2 and log2 is
// not, so these two are here. Every file that calculates has the pragma below (this header brings it): without it clang makes one rounding of a product and a sum on ARM64, and two on x64.
#pragma once

#include <array>
#include <cstdint>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

using Four = std::array<float, 4>;

double log2_of(double x);                  // of 0: minus infinity; of less: NaN
double exp2_of(double x);
float log2_float(float x);
float exp2_float(float x);

// A lane that holds a whole number: to the nearest, half to even. Less than 0 and NaN are 0, too much is the largest.
uint32_t whole(float value);

// 0..1 as a whole number of `top` steps, to the nearest, half upwards. NaN is 0.
inline uint32_t to_steps(float value, uint32_t top) {
    if (!(value > 0)) return 0;
    if (value >= 1) return top;
    return uint32_t(double(value) * top + 0.5);
}
inline float cut(float value) { return value > 0 ? (value < 1 ? value : 1.0f) : 0.0f; }      // to 0..1; NaN is 0

// Half precision, for Format::rgba16f: to the nearest, half to even; every NaN is 0x7E00.
uint16_t to_half(float value);
float from_half(uint16_t bits);

}  // namespace nue::legacy::raster::software
