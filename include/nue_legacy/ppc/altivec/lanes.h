// A vector register as lanes, and what every group of vector instructions uses: the choice between two vectors, CR6, VSCR. Part of altivec.h.
#pragma once
#include "nue_legacy/ppc/types.h"

#include <type_traits>

namespace nue::legacy::ppc {

typedef int8_t PPCLanesS8 __attribute__((vector_size(16)));
typedef uint8_t PPCLanesU8 __attribute__((vector_size(16)));
typedef int16_t PPCLanesS16 __attribute__((vector_size(16)));
typedef uint16_t PPCLanesU16 __attribute__((vector_size(16)));
typedef int32_t PPCLanesS32 __attribute__((vector_size(16)));
typedef uint32_t PPCLanesU32 __attribute__((vector_size(16)));
typedef int64_t PPCLanesS64 __attribute__((vector_size(16)));
typedef uint64_t PPCLanesU64 __attribute__((vector_size(16)));
typedef float PPCLanesF32 __attribute__((vector_size(16)));
typedef double PPCLanesF64 __attribute__((vector_size(16)));

// 128 bits, made from a register or from any kind of lanes (the result of a comparison is one), and given back to a register.
struct PPCVec {
    PPCLanesU8 v;
    template <class Lanes> requires (sizeof(Lanes) == 16 && !std::is_class_v<Lanes> && !std::is_union_v<Lanes>) PPCVec(Lanes lanes) : v((PPCLanesU8)lanes) {}
    PPCVec(const PPCVRegister& r) : v(*reinterpret_cast<const PPCLanesU8*>(&r)) {}
    operator PPCVRegister() const { PPCVRegister r; *reinterpret_cast<PPCLanesU8*>(&r) = v; return r; }

    PPCLanesS8 s8() const { return (PPCLanesS8)v; }
    PPCLanesU8 u8() const { return v; }
    PPCLanesS16 s16() const { return (PPCLanesS16)v; }
    PPCLanesU16 u16() const { return (PPCLanesU16)v; }
    PPCLanesS32 s32() const { return (PPCLanesS32)v; }
    PPCLanesU32 u32() const { return (PPCLanesU32)v; }
    PPCLanesU64 u64() const { return (PPCLanesU64)v; }
    PPCLanesF32 f32() const { return (PPCLanesF32)v; }
    simde__m128i i() const { return (simde__m128i)v; }                  // for simde
    simde__m128 f() const { return (simde__m128)v; }
};
static_assert(sizeof(PPCVec) == sizeof(PPCVRegister) && alignof(PPCVRegister) == 16);

inline PPCVec ppc_vchoose(PPCVec mask, PPCVec yes, PPCVec no) { return (yes.v & mask.v) | (no.v & ~mask.v); }       // the bits of `yes` where the mask has ones

inline bool ppc_vany(PPCVec v) {                                        // a bit is set somewhere
#if defined(__x86_64__) || defined(_M_X64)
    return !simde_mm_testz_si128(v.i(), v.i());
#else
    const PPCLanesU64 d = v.u64();
    return (d[0] | d[1]) != 0;
#endif
}

// ---- CR6 after a comparison with a point: the first bit says that it held in every element, the third that it held in none.
inline uint32_t ppc_vcr6(PPCVec mask) {
#if defined(__x86_64__) || defined(_M_X64)
    const int m = simde_mm_movemask_epi8(mask.i());
    return uint32_t(m == 0xFFFF) << 3 | uint32_t(m == 0) << 1;
#else
    const PPCLanesU64 d = mask.u64();
    return uint32_t((d[0] & d[1]) == ~0ull) << 3 | uint32_t((d[0] | d[1]) == 0) << 1;
#endif
}
inline uint32_t ppc_vcr6_bounds(PPCVec r) { return uint32_t(!ppc_vany(r)) << 1; }                            // vcmpbfp.: the third bit says that all are within bounds

// ---- VSCR: NJ, with which denormal numbers count as 0, and SAT, which an instruction sets when it had to cut a result, and which stays until the guest writes it.
inline constexpr uint32_t kPpcNonJava = 0x10000, kPpcSat = 1;
inline PPCVec ppc_vscr(uint32_t vscr) { return PPCLanesU32{vscr, 0, 0, 0}; }                                 // mfvscr: in the last word

// An instruction that saturates gets ctx.vscr, or kPpcNoSat in a program without mfvscr, where nobody can see SAT and nothing is computed for it.
struct PPCNoSat {};
inline constexpr PPCNoSat kPpcNoSat{};
inline void ppc_vsat(uint32_t& vscr, bool cut) { vscr |= uint32_t(cut); }
inline void ppc_vsat(uint32_t& vscr, PPCVec cut) { ppc_vsat(vscr, ppc_vany(cut)); }                          // where anything is set, a result was cut
inline void ppc_vsat(const PPCNoSat&, bool) {}
inline void ppc_vsat(const PPCNoSat&, PPCVec) {}
// `cut` is the result, `whole` what it would be if it went round: they differ exactly where it was cut.
template <class S> inline PPCVec ppc_vcut(S& sat, PPCVec cut, PPCVec whole) { ppc_vsat(sat, PPCVec(cut.v ^ whole.v)); return cut; }

}  // namespace nue::legacy::ppc
