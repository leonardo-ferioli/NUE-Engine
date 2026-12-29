// NUE's own file beside those of totk-pc-recomp: what simd.h and simd_fp.h use of that project's cpu.h, laid over NUE's context. Nothing else of it is here.
//
// simd.h comes in through nue_legacy/arm/a64/float.h, which puts it into the namespace nue::legacy::arm::a64_set; so the standard headers it names are included here first.
#pragma once
#include "nue_legacy/arm/a64/context.h"

#include <fenv.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace nue::legacy::arm::a64_set {

// The fields v, fpcr, fp_th_s, fp_th_d and fp_arg. a64_set_fpcr keeps the limits in fp_th_* and the host's flush-to-zero bits as the set expects them: the host always
// rounds to nearest, and flushes when the guest does.
using Cpu = A64Context;

// Memory of the structure loads and stores: any address, and the compiler may join neighbours.
typedef uint8_t u8a __attribute__((may_alias));
typedef uint16_t u16u __attribute__((aligned(1), may_alias));
typedef uint32_t u32u __attribute__((aligned(1), may_alias));
typedef uint64_t u64u __attribute__((aligned(1), may_alias));
#define LD8(a) (*(const u8a*)(uintptr_t)(a))
#define LD16(a) (*(const u16u*)(uintptr_t)(a))
#define LD32(a) (*(const u32u*)(uintptr_t)(a))
#define LD64(a) (*(const u64u*)(uintptr_t)(a))
#define ST8(a, v) (*(u8a*)(uintptr_t)(a) = (uint8_t)(v))
#define ST16(a, v) (*(u16u*)(uintptr_t)(a) = (uint16_t)(v))
#define ST32(a, v) (*(u32u*)(uintptr_t)(a) = (uint32_t)(v))
#define ST64(a, v) (*(u64u*)(uintptr_t)(a) = (uint64_t)(v))

#if defined(__aarch64__)
// The rounding field of an x64 processor's control register, which the slow paths turn around one operation: 0 nearest, 0x2000 down, 0x4000 up, 0x6000 towards zero. ARM
// numbers up and down the other way round. Only that field exists here, because the set looks at no other.
static inline unsigned _mm_getcsr(void) {
    uint64_t v;
    __asm__ volatile("mrs %0, fpcr" : "=r"(v));
    return (unsigned)((v >> 23 & 1) << 13 | (v >> 22 & 1) << 14);
}
static inline void _mm_setcsr(unsigned mode) {
    uint64_t v;
    __asm__ volatile("mrs %0, fpcr" : "=r"(v));
    v = (v & ~(uint64_t)0xC00000) | (uint64_t)(mode >> 13 & 1) << 23 | (uint64_t)(mode >> 14 & 1) << 22;
    __asm__ volatile("msr fpcr, %0" : : "r"(v));
}
#endif

}  // namespace nue::legacy::arm::a64_set
