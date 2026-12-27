// add, subtract, logic, increment, for 8, 16 and 32 bits. T is the operand's unsigned type; N the flags somebody reads (X86_CF ...). The result is returned.
#pragma once
#include "nue_legacy/x86/flags.h"

#include <limits>
#include <type_traits>

namespace nue::legacy::x86 {

template <class T> inline constexpr unsigned x86_bits = sizeof(T) * 8;
template <class T> X86_INLINE uint32_t x86_msb(T v) { return uint32_t(v) >> (x86_bits<T> - 1) & 1; }
template <class T> X86_INLINE int32_t x86_signed(T v) { return int32_t(std::make_signed_t<T>(v)); }                 // the operand as a signed number

// al, ax or eax: what cmpxchg, the string instructions, multiplies and divides work on without naming it.
template <class T> X86_INLINE T x86_accumulator(const X86Context& ctx) { return T(ctx.eax.u32); }
template <class T> X86_INLINE void x86_set_accumulator(X86Context& ctx, T v) {
    if constexpr (sizeof(T) == 1) ctx.eax.l = v;
    else if constexpr (sizeof(T) == 2) ctx.eax.u16 = v;
    else ctx.eax.u32 = v;
}

// ZF, SF and PF of a result.
template <uint32_t N, class T> X86_INLINE void x86_result(X86Flags& f, T r) {
    if constexpr (N & X86_ZF) f.zf = r == 0;
    if constexpr (N & X86_SF) f.sf = x86_msb<T>(r);
    if constexpr (N & X86_PF) f.pf = x86_parity(uint32_t(r));
}
template <uint32_t N, class T> X86_INLINE T x86_add(X86Flags& f, T a, T b) {
    const T r = T(a + b);
    if constexpr (N & X86_CF) f.cf = r < a;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T((a ^ r) & (b ^ r)));
    if constexpr (N & X86_AF) f.af = uint32_t(a ^ b ^ r) >> 4 & 1;
    x86_result<N, T>(f, r);
    return r;
}
template <uint32_t N, class T> X86_INLINE T x86_adc(X86Flags& f, T a, T b) {
    const uint64_t wide = uint64_t(a) + b + f.cf;
    const T r = T(wide);
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T((a ^ r) & (b ^ r)));
    if constexpr (N & X86_AF) f.af = uint32_t(a ^ b ^ r) >> 4 & 1;
    if constexpr (N & X86_CF) f.cf = uint32_t(wide >> x86_bits<T>) & 1;
    x86_result<N, T>(f, r);
    return r;
}
template <uint32_t N, class T> X86_INLINE T x86_sub(X86Flags& f, T a, T b) {       // cmp: the result is not used
    const T r = T(a - b);
    if constexpr (N & X86_CF) f.cf = a < b;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T((a ^ b) & (a ^ r)));
    if constexpr (N & X86_AF) f.af = uint32_t(a ^ b ^ r) >> 4 & 1;
    x86_result<N, T>(f, r);
    return r;
}
template <uint32_t N, class T> X86_INLINE T x86_sbb(X86Flags& f, T a, T b) {
    const uint64_t wide = uint64_t(a) - b - f.cf;
    const T r = T(wide);
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T((a ^ b) & (a ^ r)));
    if constexpr (N & X86_AF) f.af = uint32_t(a ^ b ^ r) >> 4 & 1;
    if constexpr (N & X86_CF) f.cf = uint32_t(wide >> x86_bits<T>) & 1;
    x86_result<N, T>(f, r);
    return r;
}
template <uint32_t N, class T> X86_INLINE T x86_neg(X86Flags& f, T a) { return x86_sub<N, T>(f, T(0), a); }
template <uint32_t N, class T> X86_INLINE T x86_inc(X86Flags& f, T a) { return x86_add<N & ~X86_CF, T>(f, a, T(1)); }
template <uint32_t N, class T> X86_INLINE T x86_dec(X86Flags& f, T a) { return x86_sub<N & ~X86_CF, T>(f, a, T(1)); }
// and, or, xor, test: `r` is the result. AF is undefined on the processor; 0 here.
template <uint32_t N, class T> X86_INLINE T x86_logic(X86Flags& f, T r) {
    if constexpr (N & X86_CF) f.cf = 0;
    if constexpr (N & X86_OF) f.of = 0;
    if constexpr (N & X86_AF) f.af = 0;
    x86_result<N, T>(f, r);
    return r;
}

}  // namespace nue::legacy::x86
