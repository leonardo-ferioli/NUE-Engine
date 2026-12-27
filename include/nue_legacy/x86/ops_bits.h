// Helpers of generated code: bt bts btr btc bsf bsr, and the decimal adjustments daa das aaa aas aam aad.
// Flags the manual leaves open keep their value.
#pragma once
#include "nue_legacy/x86/ops_arith.h"

namespace nue::legacy::x86 {

// With a register as index and memory as operand, the operand is a string of bits that starts at `address` and goes both ways: the address of the word that has the bit.
template <class T> X86_INLINE uint32_t x86_bit_address(uint32_t address, T index) {
    static_assert(sizeof(T) >= 2);
    return address + uint32_t(x86_signed<T>(index) >> (sizeof(T) == 2 ? 4 : 5)) * uint32_t(sizeof(T));
}
// The bit goes to CF. The other three return the operand with the bit set, cleared or turned.
template <uint32_t N, class T> X86_INLINE void x86_bt(X86Flags& f, T a, uint32_t index) {
    if constexpr (N & X86_CF) f.cf = uint32_t(a) >> (index & (x86_bits<T> - 1)) & 1;
}
template <class T> X86_INLINE T x86_bit(uint32_t index) { return T(1u << (index & (x86_bits<T> - 1))); }
template <uint32_t N, class T> X86_INLINE T x86_bts(X86Flags& f, T a, uint32_t index) { x86_bt<N, T>(f, a, index); return T(a | x86_bit<T>(index)); }
template <uint32_t N, class T> X86_INLINE T x86_btr(X86Flags& f, T a, uint32_t index) { x86_bt<N, T>(f, a, index); return T(a & ~x86_bit<T>(index)); }
template <uint32_t N, class T> X86_INLINE T x86_btc(X86Flags& f, T a, uint32_t index) { x86_bt<N, T>(f, a, index); return T(a ^ x86_bit<T>(index)); }

// `old` is the destination: this processor leaves it alone when the source is 0.
template <uint32_t N, class T> X86_INLINE T x86_bsf(X86Flags& f, T old, T a) {
    if constexpr (N & X86_ZF) f.zf = a == 0;
    return a ? T(__builtin_ctz(uint32_t(a))) : old;
}
template <uint32_t N, class T> X86_INLINE T x86_bsr(X86Flags& f, T old, T a) {
    if constexpr (N & X86_ZF) f.zf = a == 0;
    return a ? T(31 - __builtin_clz(uint32_t(a))) : old;
}

// ---- decimal: al and ah as digits. These read AF and CF.
template <uint32_t N> X86_INLINE void x86_daa(X86Flags& f, X86Context& ctx) {
    const uint32_t old = ctx.eax.l, carry = f.cf;
    f.af = (old & 15) > 9 || f.af;
    f.cf = old > 0x99 || carry;
    ctx.eax.l = uint8_t(old + (f.af ? 6 : 0) + (f.cf ? 0x60 : 0));
    x86_result<N, uint8_t>(f, ctx.eax.l);
}
template <uint32_t N> X86_INLINE void x86_das(X86Flags& f, X86Context& ctx) {
    const uint32_t old = ctx.eax.l, carry = f.cf;
    f.af = (old & 15) > 9 || f.af;
    const uint32_t high = old > 0x99 || carry;
    f.cf = high || (f.af && old < 6);                                                // the first step may borrow without the second
    ctx.eax.l = uint8_t(old - (f.af ? 6 : 0) - (high ? 0x60 : 0));
    x86_result<N, uint8_t>(f, ctx.eax.l);
}
template <uint32_t N> X86_INLINE void x86_aaa(X86Flags& f, X86Context& ctx) {
    f.cf = f.af = (ctx.eax.l & 15) > 9 || f.af;
    if (f.af) ctx.eax.u16 = uint16_t(ctx.eax.u16 + 0x106);
    ctx.eax.l &= 15;
}
template <uint32_t N> X86_INLINE void x86_aas(X86Flags& f, X86Context& ctx) {
    f.cf = f.af = (ctx.eax.l & 15) > 9 || f.af;
    if (f.af) ctx.eax.u16 = uint16_t(ctx.eax.u16 - 0x106);
    ctx.eax.l &= 15;
}
// `by` is 10 in the documented form. The emitter answers 0 (a divide error) itself.
template <uint32_t N> X86_INLINE void x86_aam(X86Flags& f, X86Context& ctx, uint8_t by) {
    const uint8_t v = ctx.eax.l;
    ctx.eax.h = uint8_t(v / by);
    ctx.eax.l = uint8_t(v % by);
    x86_result<N, uint8_t>(f, ctx.eax.l);
}
template <uint32_t N> X86_INLINE void x86_aad(X86Flags& f, X86Context& ctx, uint8_t by) {
    ctx.eax.u16 = uint8_t(ctx.eax.l + ctx.eax.h * by);
    x86_result<N, uint8_t>(f, ctx.eax.l);
}

}  // namespace nue::legacy::x86
