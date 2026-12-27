// Helpers of generated code: mul imul div idiv. A multiply says in CF and OF whether the upper half matters; the other flags are open in the manual and keep their
// value, as they all do after a divide.
#pragma once
#include "nue_legacy/x86/machine.hpp"
#include "nue_legacy/x86/ops_arith.h"

namespace nue::legacy::x86 {

// The pair a multiply fills and a divide starts from: ax for bytes, dx:ax, edx:eax.
template <class T> X86_INLINE uint64_t x86_pair(const X86Context& ctx) {
    if constexpr (sizeof(T) == 1) return ctx.eax.u16;
    else if constexpr (sizeof(T) == 2) return uint32_t(ctx.edx.u16) << 16 | ctx.eax.u16;
    else return uint64_t(ctx.edx.u32) << 32 | ctx.eax.u32;
}
template <class T> X86_INLINE void x86_set_pair(X86Context& ctx, T low, T high) {
    if constexpr (sizeof(T) == 1) { ctx.eax.l = low; ctx.eax.h = high; }
    else if constexpr (sizeof(T) == 2) { ctx.eax.u16 = low; ctx.edx.u16 = high; }
    else { ctx.eax.u32 = low; ctx.edx.u32 = high; }
}
template <uint32_t N> X86_INLINE void x86_overflow(X86Flags& f, bool over) {
    if constexpr (N & X86_CF) f.cf = over;
    if constexpr (N & X86_OF) f.of = over;
}

template <uint32_t N, class T> X86_INLINE void x86_mul(X86Flags& f, X86Context& ctx, T v) {
    const uint64_t r = uint64_t(x86_accumulator<T>(ctx)) * v;
    const T high = T(r >> x86_bits<T>);
    x86_set_pair<T>(ctx, T(r), high);
    x86_overflow<N>(f, high != 0);
}
template <uint32_t N, class T> X86_INLINE void x86_imul(X86Flags& f, X86Context& ctx, T v) {
    const int64_t r = int64_t(x86_signed<T>(x86_accumulator<T>(ctx))) * x86_signed<T>(v);
    x86_set_pair<T>(ctx, T(r), T(uint64_t(r) >> x86_bits<T>));
    x86_overflow<N>(f, r != x86_signed<T>(T(r)));
}
// imul r, r/m and imul r, r/m, immediate: the lower half only
template <uint32_t N, class T> X86_INLINE T x86_imul(X86Flags& f, T a, T b) {
    const int64_t r = int64_t(x86_signed<T>(a)) * x86_signed<T>(b);
    x86_overflow<N>(f, r != x86_signed<T>(T(r)));
    return T(r);
}

// 0, or the status of the fault, and then every register is as it was.
template <class T> X86_INLINE uint32_t x86_div(X86Context& ctx, T v) {
    if (!v) return kStatusIntegerDivideByZero;
    const uint64_t a = x86_pair<T>(ctx), q = a / v;
    if (q >> x86_bits<T>) return kStatusIntegerOverflow;
    x86_set_pair<T>(ctx, T(q), T(a % v));
    return 0;
}
template <class T> X86_INLINE uint32_t x86_idiv(X86Context& ctx, T v) {
    if (!v) return kStatusIntegerDivideByZero;
    const uint64_t pair = x86_pair<T>(ctx);
    const int64_t a = sizeof(T) == 1 ? int64_t(int16_t(pair)) : sizeof(T) == 2 ? int64_t(int32_t(pair)) : int64_t(pair), by = x86_signed<T>(v);
    if (by == -1 && a == std::numeric_limits<int64_t>::min()) return kStatusIntegerOverflow;     // the host's divide would fault as well
    const int64_t q = a / by;
    if (q != x86_signed<T>(T(q))) return kStatusIntegerOverflow;
    x86_set_pair<T>(ctx, T(q), T(a % by));
    return 0;
}

}  // namespace nue::legacy::x86
