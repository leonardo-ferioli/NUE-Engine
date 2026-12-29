// Scalar floating point for recompiled 64-bit code: the rounding, NaN and flush-to-zero rules of the processor, conversions, compares. Thin names over the header set in
// src/legacy/arm/third_party/totk-pc-recomp. Written by the package arm-a64-float.
#pragma once
#include "nue_legacy/arm/a64/memory.h"

#include "totk-pc-recomp/cpu.h"
#if defined(__x86_64__)
#define RT_FPFORM 1                                                          // shorter tests of a result and cvttss2si: the same results (simd_fp.h)
#endif
namespace nue::legacy::arm::a64_set {
#include "totk-pc-recomp/simd.h"
}
