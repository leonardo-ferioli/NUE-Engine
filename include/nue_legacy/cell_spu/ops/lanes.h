// A register as lanes of clang's vectors, which become one instruction on either host. Part of ops.h.
//
// Lane 0 holds the guest's last element, and every lane is in the host's byte order (context.h). So what works on each element by itself needs no thought; only what names an
// element or a byte by its number has to count from the other end.
#pragma once
#include "nue_legacy/cell_spu/context.h"

namespace nue::legacy::cell_spu {

typedef int8_t SPULanesS8 __attribute__((vector_size(16)));
typedef uint8_t SPULanesU8 __attribute__((vector_size(16)));
typedef int16_t SPULanesS16 __attribute__((vector_size(16)));
typedef uint16_t SPULanesU16 __attribute__((vector_size(16)));
typedef int32_t SPULanesS32 __attribute__((vector_size(16)));
typedef uint32_t SPULanesU32 __attribute__((vector_size(16)));
typedef int64_t SPULanesS64 __attribute__((vector_size(16)));
typedef uint64_t SPULanesU64 __attribute__((vector_size(16)));
typedef float SPULanesF32 __attribute__((vector_size(16)));
typedef double SPULanesF64 __attribute__((vector_size(16)));

inline SPULanesS8 spu_s8(const SPURegister& r) { return (SPULanesS8)r.v; }
inline SPULanesU8 spu_u8(const SPURegister& r) { return (SPULanesU8)r.v; }
inline SPULanesS16 spu_s16(const SPURegister& r) { return (SPULanesS16)r.v; }
inline SPULanesU16 spu_u16(const SPURegister& r) { return (SPULanesU16)r.v; }
inline SPULanesS32 spu_s32(const SPURegister& r) { return (SPULanesS32)r.v; }
inline SPULanesU32 spu_u32(const SPURegister& r) { return (SPULanesU32)r.v; }
inline SPULanesS64 spu_s64(const SPURegister& r) { return (SPULanesS64)r.v; }
inline SPULanesU64 spu_u64(const SPURegister& r) { return (SPULanesU64)r.v; }
inline SPULanesF32 spu_f32(const SPURegister& r) { return (SPULanesF32)r.v; }

// A register from any 16 bytes of lanes: also from the result of a comparison, which has a type of its own.
template <class Lanes> requires (sizeof(Lanes) == 16) inline SPURegister spu_from(Lanes v) { SPURegister r; r.v = (simde__m128i)v; return r; }

// The same number in every lane.
inline SPULanesU8 spu_all8(uint8_t n) { return SPULanesU8{} + n; }
inline SPULanesU16 spu_all16(uint16_t n) { return SPULanesU16{} + n; }
inline SPULanesU32 spu_all32(uint32_t n) { return SPULanesU32{} + n; }

inline SPULanesU32 spu_choose(SPULanesU32 mask, SPULanesU32 yes, SPULanesU32 no) { return (yes & mask) | (no & ~mask); }     // the bits of `yes` where the mask has ones

inline bool spu_any(SPULanesU32 v) {                                    // a bit is set somewhere
#if defined(__x86_64__) || defined(_M_X64)
    return !simde_mm_testz_si128((simde__m128i)v, (simde__m128i)v);
#else
    const SPULanesU64 d = (SPULanesU64)v;
    return (d[0] | d[1]) != 0;
#endif
}

// Bytes of `a` by the numbers in `at`: nothing where the top bit of a number is set, otherwise the lane its lower four bits say.
inline SPURegister spu_table(const SPURegister& a, SPULanesU8 at) { return spu_from(simde_mm_shuffle_epi8(a.v, (simde__m128i)at)); }
inline constexpr SPULanesU8 kSpuCount = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};

}  // namespace nue::legacy::cell_spu
