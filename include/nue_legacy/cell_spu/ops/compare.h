// Comparisons: all ones in an element where they hold. And the conditions of asserts and branches. Part of ops.h.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

namespace nue::legacy::cell_spu {

inline SPURegister spu_ceqb(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u8(ra) == spu_u8(rb)); }
inline SPURegister spu_ceqh(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u16(ra) == spu_u16(rb)); }
inline SPURegister spu_ceq(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u32(ra) == spu_u32(rb)); }
inline SPURegister spu_cgtb(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_s8(ra) > spu_s8(rb)); }
inline SPURegister spu_cgth(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_s16(ra) > spu_s16(rb)); }
inline SPURegister spu_cgt(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_s32(ra) > spu_s32(rb)); }
inline SPURegister spu_clgtb(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u8(ra) > spu_u8(rb)); }
inline SPURegister spu_clgth(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u16(ra) > spu_u16(rb)); }
inline SPURegister spu_clgt(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_u32(ra) > spu_u32(rb)); }

// With a number: its lower 8 bits for bytes. For the logical ones too the sign is spread first.
inline SPURegister spu_ceqbi(const SPURegister& ra, int32_t i10) { return spu_ceqb(ra, spu_from(spu_all8(uint8_t(i10)))); }
inline SPURegister spu_ceqhi(const SPURegister& ra, int32_t i10) { return spu_ceqh(ra, spu_from(spu_all16(uint16_t(i10)))); }
inline SPURegister spu_ceqi(const SPURegister& ra, int32_t i10) { return spu_ceq(ra, spu_from(spu_all32(uint32_t(i10)))); }
inline SPURegister spu_cgtbi(const SPURegister& ra, int32_t i10) { return spu_cgtb(ra, spu_from(spu_all8(uint8_t(i10)))); }
inline SPURegister spu_cgthi(const SPURegister& ra, int32_t i10) { return spu_cgth(ra, spu_from(spu_all16(uint16_t(i10)))); }
inline SPURegister spu_cgti(const SPURegister& ra, int32_t i10) { return spu_cgt(ra, spu_from(spu_all32(uint32_t(i10)))); }
inline SPURegister spu_clgtbi(const SPURegister& ra, int32_t i10) { return spu_clgtb(ra, spu_from(spu_all8(uint8_t(i10)))); }
inline SPURegister spu_clgthi(const SPURegister& ra, int32_t i10) { return spu_clgth(ra, spu_from(spu_all16(uint16_t(i10)))); }
inline SPURegister spu_clgti(const SPURegister& ra, int32_t i10) { return spu_clgt(ra, spu_from(spu_all32(uint32_t(i10)))); }

// ---- the first word alone: the SPU halts where one of these holds
inline bool spu_heq(const SPURegister& ra, const SPURegister& rb) { return ra.u32[3] == rb.u32[3]; }
inline bool spu_hgt(const SPURegister& ra, const SPURegister& rb) { return ra.s32[3] > rb.s32[3]; }
inline bool spu_hlgt(const SPURegister& ra, const SPURegister& rb) { return ra.u32[3] > rb.u32[3]; }
inline bool spu_heqi(const SPURegister& ra, int32_t i10) { return ra.s32[3] == i10; }
inline bool spu_hgti(const SPURegister& ra, int32_t i10) { return ra.s32[3] > i10; }
inline bool spu_hlgti(const SPURegister& ra, int32_t i10) { return ra.u32[3] > uint32_t(i10); }

// ---- what a conditional branch asks: brz and biz, brnz and binz, brhz and bihz, brhnz and bihnz. The halfword is the lower one of the first word.
inline bool spu_is_zero(const SPURegister& rt) { return rt.u32[3] == 0; }
inline bool spu_not_zero(const SPURegister& rt) { return rt.u32[3] != 0; }
inline bool spu_half_is_zero(const SPURegister& rt) { return rt.u16[6] == 0; }
inline bool spu_half_not_zero(const SPURegister& rt) { return rt.u16[6] != 0; }

}  // namespace nue::legacy::cell_spu
