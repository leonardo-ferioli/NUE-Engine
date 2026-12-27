// The status registers. The parts that code uses all the time (T, S, Q, M, the active register banks) are apart in the context; these put them together and take them apart.
#pragma once

#include "nue_legacy/sh/rounding.hpp"

namespace nue::legacy::sh::ops::status {

inline uint32_t read_sr(const Context& ctx) { return ctx.sr | ctx.m << 9 | ctx.q << 8 | ctx.s << 1 | ctx.t; }

inline void swap_words(uint32_t* a, uint32_t* b, unsigned count) { for (unsigned i = 0; i < count; ++i) { const uint32_t v = a[i]; a[i] = b[i]; b[i] = v; } }

inline constexpr bool second_bank(uint32_t sr) { return (sr & (kSrMd | kSrRb)) == (kSrMd | kSrRb); }

// `ldc Rm,SR`, `rte`, the entry of an exception. A write may let a waiting interrupt through: generated code has a checkpoint after it (SH_SR_WRITTEN).
template <Profile P> inline void write_sr(Context& ctx, uint32_t value) {
    value &= sr_bits(P);
    if constexpr (P == Profile::sh4) if (second_bank(value) != second_bank(ctx.sr)) swap_words(ctx.r, ctx.bank, 8);
    ctx.sr = value & ~kSrSeparate;
    ctx.t = value & 1;
    ctx.s = value >> 1 & 1;
    ctx.q = value >> 8 & 1;
    ctx.m = value >> 9 & 1;
}

inline unsigned interrupt_mask(const Context& ctx) { return ctx.sr >> 4 & 15; }

// `lds Rm,FPSCR`, `frchg`, `fschg`: the other bank of registers when FR changes, and the host's rounding.
inline void write_fpscr(Context& ctx, uint32_t value) {
    value &= kFpscrBits;
    if ((value ^ ctx.fpscr) & kFpscrFr) swap_words(ctx.fr, ctx.xf, 16);
    const bool modes = ((value ^ ctx.fpscr) & kFpscrModes) != 0;
    ctx.fpscr = value;
    if (modes) set_float_modes(value);
}

}  // namespace nue::legacy::sh::ops::status
