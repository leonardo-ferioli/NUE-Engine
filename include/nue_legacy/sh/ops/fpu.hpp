// Floating point of the SH-4: what an instruction does under each setting of FPSCR.PR and SZ. Not written yet: the package of the FPU group fills it (src/legacy/sh/emit/fpu.cpp says what the code calls).
// Generated code and the interpreter use the same functions. Registers are bit patterns (context.hpp); to_float and to_bits are the way to a number and back.
#pragma once

#include "nue_legacy/sh/context.hpp"

#include <cstring>

namespace nue::legacy::sh::ops::fpu {

inline float to_float(uint32_t bits) { float v; std::memcpy(&v, &bits, 4); return v; }
inline uint32_t to_bits(float v) { uint32_t bits; std::memcpy(&bits, &v, 4); return bits; }
inline double to_double(uint32_t high, uint32_t low) { const uint64_t bits = uint64_t(high) << 32 | low; double v; std::memcpy(&v, &bits, 8); return v; }
inline double pair(const uint32_t* first) { return to_double(first[0], first[1]); }                         // DRn: pair(&ctx.fr[n])
inline void set_pair(uint32_t* first, double v) { uint64_t bits; std::memcpy(&bits, &v, 8); first[0] = uint32_t(bits >> 32); first[1] = uint32_t(bits); }

}  // namespace nue::legacy::sh::ops::fpu
