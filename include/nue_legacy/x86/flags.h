// The six arithmetic flags as locals of a generated function, and the conditions that read them.
//
// `X86Flags f;` stands at the top of every generated function that uses flags. A helper computes only the flags of its mask `N`: the recompiler knows which ones a
// later instruction can read. Helpers are always inlined, so the compiler keeps the six in registers or drops them. One that is not inlined would force all of
// them into memory.
#pragma once
#include "nue_legacy/x86/context.h"

#define X86_INLINE [[gnu::always_inline]] inline

namespace nue::legacy::x86 {

struct X86Flags { uint32_t cf = 0, pf = 0, af = 0, zf = 0, sf = 0, of = 0; };        // each 0 or 1

X86_INLINE uint32_t x86_parity(uint32_t v) { return uint32_t(__builtin_parity(v & 0xFF)) ^ 1u; }

// Between functions, and for pushfd, lahf and the like.
template <uint32_t N = X86_ARITHMETIC> X86_INLINE void x86_save_flags(X86Context& ctx, const X86Flags& f) {
    uint32_t v = 0;
    if constexpr (N & X86_CF) v |= f.cf;
    if constexpr (N & X86_PF) v |= f.pf << 2;
    if constexpr (N & X86_AF) v |= f.af << 4;
    if constexpr (N & X86_ZF) v |= f.zf << 6;
    if constexpr (N & X86_SF) v |= f.sf << 7;
    if constexpr (N & X86_OF) v |= f.of << 11;
    ctx.eflags = (ctx.eflags & ~(N & X86_ARITHMETIC)) | v;
}
template <uint32_t N = X86_ARITHMETIC> X86_INLINE void x86_load_flags(const X86Context& ctx, X86Flags& f) {
    const uint32_t v = ctx.eflags;
    if constexpr (N & X86_CF) f.cf = v & 1;
    if constexpr (N & X86_PF) f.pf = v >> 2 & 1;
    if constexpr (N & X86_AF) f.af = v >> 4 & 1;
    if constexpr (N & X86_ZF) f.zf = v >> 6 & 1;
    if constexpr (N & X86_SF) f.sf = v >> 7 & 1;
    if constexpr (N & X86_OF) f.of = v >> 11 & 1;
}

// The sixteen conditions, by the low four bits of the opcode of jcc, setcc and cmovcc.
#define X86_CC_O (f.of)
#define X86_CC_NO (!f.of)
#define X86_CC_B (f.cf)
#define X86_CC_NB (!f.cf)
#define X86_CC_Z (f.zf)
#define X86_CC_NZ (!f.zf)
#define X86_CC_BE (f.cf | f.zf)
#define X86_CC_NBE (!(f.cf | f.zf))
#define X86_CC_S (f.sf)
#define X86_CC_NS (!f.sf)
#define X86_CC_P (f.pf)
#define X86_CC_NP (!f.pf)
#define X86_CC_L (f.sf ^ f.of)
#define X86_CC_NL (!(f.sf ^ f.of))
#define X86_CC_LE (f.zf | (f.sf ^ f.of))
#define X86_CC_NLE (!(f.zf | (f.sf ^ f.of)))

}  // namespace nue::legacy::x86
