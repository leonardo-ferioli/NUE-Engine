// Registers of the MIPS processors of the family, and the only functions that generated code uses to read and write them.
//
//   lo32(r)       the low 32 bits                          set32(r, v)   a 32-bit result: 64-bit and 128-bit registers get its sign extension
//   lo64(r)       the low 64 bits (sign extended from 32)  set64(r, v)   a 64-bit result: the upper half of a 128-bit register stays as it was
//
// The same integer code is therefore written once for the PlayStation's R3000A (32 bits), the Nintendo 64's VR4300 (64), the PlayStation 2's R5900 (128) and
// the PSP's Allegrex (32). Hosts are little-endian: member 0 of an array is the least significant part.
#pragma once

#include <cstdint>

namespace nue::legacy::mips {

union Reg32 { uint32_t u32; int32_t s32; };
union Reg64 { uint64_t u64; int64_t s64; uint32_t u32; int32_t s32; };
union alignas(16) Reg128 {
    uint64_t u64[2]; int64_t s64[2]; uint32_t u32[4]; int32_t s32[4]; uint16_t u16[8]; int16_t s16[8]; uint8_t u8[16]; int8_t s8[16]; float f32[4];
};

// Floating point registers. A processor with singles only has 32-bit ones.
union Fpr32 { uint32_t u32; int32_t s32; float f32; };
union Fpr64 { uint64_t u64; int64_t s64; double f64; uint32_t u32; int32_t s32; float f32; };

// Four lanes: a register of the PlayStation 2's vector units (0 = x .. 3 = w).
union alignas(16) Vec4 { float f32[4]; uint32_t u32[4]; int32_t s32[4]; };

inline uint32_t lo32(const Reg32& r) { return r.u32; }
inline uint32_t lo32(const Reg64& r) { return uint32_t(r.u64); }
inline uint32_t lo32(const Reg128& r) { return r.u32[0]; }
inline int32_t slo32(const Reg32& r) { return r.s32; }
inline int32_t slo32(const Reg64& r) { return int32_t(uint32_t(r.u64)); }
inline int32_t slo32(const Reg128& r) { return r.s32[0]; }

inline uint64_t lo64(const Reg32& r) { return uint64_t(int64_t(r.s32)); }
inline uint64_t lo64(const Reg64& r) { return r.u64; }
inline uint64_t lo64(const Reg128& r) { return r.u64[0]; }
inline int64_t slo64(const Reg32& r) { return r.s32; }
inline int64_t slo64(const Reg64& r) { return r.s64; }
inline int64_t slo64(const Reg128& r) { return r.s64[0]; }

inline void set32(Reg32& r, uint32_t v) { r.u32 = v; }
inline void set32(Reg64& r, uint32_t v) { r.s64 = int64_t(int32_t(v)); }
inline void set32(Reg128& r, uint32_t v) { r.s64[0] = int64_t(int32_t(v)); }

inline void set64(Reg32& r, uint64_t v) { r.u32 = uint32_t(v); }        // only the interpreter and the bridges use it on a 32-bit processor
inline void set64(Reg64& r, uint64_t v) { r.u64 = v; }
inline void set64(Reg128& r, uint64_t v) { r.u64[0] = v; }

}  // namespace nue::legacy::mips
