// Helpers of generated code: shl shr sar rol ror rcl rcr shld shrd. `count` is as the instruction has it, cl or the immediate: the processor looks at its low five bits,
// for 8 and 16-bit operands too. When they are 0 no flag changes, which is known only now: that is why every helper starts with that test.
//
// Where the manual leaves a flag open: AF is 0 after a shift, OF after a count above 1 is what the formula of count 1 gives, and CF is 0 when shl or shr moved everything out
// and more. Rotates touch CF and OF only.
#pragma once
#include "nue_legacy/x86/ops_arith.h"

namespace nue::legacy::x86 {

template <uint32_t N, class T> X86_INLINE T x86_shl(X86Flags& f, T a, uint32_t count) {
    const uint32_t k = count & 31;
    if (!k) return a;
    const uint64_t wide = uint64_t(a) << k;
    const uint32_t out = uint32_t(wide >> x86_bits<T>) & 1;
    const T r = T(wide);
    if constexpr (N & X86_CF) f.cf = out;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(r) ^ out;
    if constexpr (N & X86_AF) f.af = 0;
    x86_result<N, T>(f, r);
    return r;
}
template <uint32_t N, class T> X86_INLINE T x86_shr(X86Flags& f, T a, uint32_t count) {
    const uint32_t k = count & 31;
    if (!k) return a;
    const uint32_t r = uint32_t(a) >> k;
    if constexpr (N & X86_CF) f.cf = uint32_t(a) >> (k - 1) & 1;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T(r ^ (r << 1)));             // by 1: the sign before
    if constexpr (N & X86_AF) f.af = 0;
    x86_result<N, T>(f, T(r));
    return T(r);
}
template <uint32_t N, class T> X86_INLINE T x86_sar(X86Flags& f, T a, uint32_t count) {
    const uint32_t k = count & 31;
    if (!k) return a;
    const int32_t s = x86_signed<T>(a);
    const T r = T(s >> k);
    if constexpr (N & X86_CF) f.cf = uint32_t(s >> (k - 1)) & 1;
    if constexpr (N & X86_OF) f.of = 0;
    if constexpr (N & X86_AF) f.af = 0;
    x86_result<N, T>(f, r);
    return r;
}

// A count of 8 for a byte leaves the value and still sets CF.
template <uint32_t N, class T> X86_INLINE T x86_rol(X86Flags& f, T a, uint32_t count) {
    if (!(count & 31)) return a;
    const uint32_t k = count & (x86_bits<T> - 1);
    const T r = T((uint64_t(a) << k) | (uint64_t(a) >> (x86_bits<T> - k)));
    if constexpr (N & X86_CF) f.cf = uint32_t(r) & 1;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(r) ^ (uint32_t(r) & 1);
    return r;
}
template <uint32_t N, class T> X86_INLINE T x86_ror(X86Flags& f, T a, uint32_t count) {
    if (!(count & 31)) return a;
    const uint32_t k = count & (x86_bits<T> - 1);
    const T r = T((uint64_t(a) >> k) | (uint64_t(a) << (x86_bits<T> - k)));
    if constexpr (N & X86_CF) f.cf = x86_msb<T>(r);
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T(r ^ (r << 1)));
    return r;
}

// Through CF: a rotate of one bit more than the operand has, so a byte comes round after 9.
template <uint32_t N, class T> X86_INLINE T x86_rcl(X86Flags& f, T a, uint32_t count) {
    constexpr uint32_t kBits = x86_bits<T>;
    if (!(count & 31)) return a;
    const uint32_t k = (count & 31) % (kBits + 1);
    const uint64_t v = (uint64_t(f.cf) << kBits) | a;
    const uint64_t r = (v << k) | (v >> (kBits + 1 - k));
    const uint32_t out = uint32_t(r >> kBits) & 1;
    if constexpr (N & X86_CF) f.cf = out;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T(r)) ^ out;
    return T(r);
}
template <uint32_t N, class T> X86_INLINE T x86_rcr(X86Flags& f, T a, uint32_t count) {
    constexpr uint32_t kBits = x86_bits<T>;
    if (!(count & 31)) return a;
    const uint32_t k = (count & 31) % (kBits + 1);
    const uint64_t v = (uint64_t(f.cf) << kBits) | a;
    const uint64_t r = (v >> k) | (v << (kBits + 1 - k));
    if constexpr (N & X86_CF) f.cf = uint32_t(r >> kBits) & 1;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T(r ^ (r << 1)));
    return T(r);
}

// 16 and 32 bits. For 16 bits and a count above 16 the manual promises nothing; the processor then shifts `a` in once more behind `b`, and so does this.
template <uint32_t N, class T> X86_INLINE T x86_shld(X86Flags& f, T a, T b, uint32_t count) {
    static_assert(sizeof(T) >= 2);
    const uint32_t k = count & 31;
    if (!k) return a;
    uint64_t v = (uint64_t(a) << 32) | b;                                        // `a` at the top of 64 bits
    if constexpr (sizeof(T) == 2) v = ((uint64_t(a) << 32) | (uint64_t(b) << 16) | a) << 16;
    const T r = T((v << k) >> (64 - x86_bits<T>));
    if constexpr (N & X86_CF) f.cf = uint32_t(v >> (64 - k)) & 1;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T(r ^ a));
    if constexpr (N & X86_AF) f.af = 0;
    x86_result<N, T>(f, r);
    return r;
}
template <uint32_t N, class T> X86_INLINE T x86_shrd(X86Flags& f, T a, T b, uint32_t count) {
    static_assert(sizeof(T) >= 2);
    const uint32_t k = count & 31;
    if (!k) return a;
    uint64_t v = (uint64_t(b) << x86_bits<T>) | a;                               // `a` at the bottom
    if constexpr (sizeof(T) == 2) v |= uint64_t(a) << 32;
    const T r = T(v >> k);
    if constexpr (N & X86_CF) f.cf = uint32_t(v >> (k - 1)) & 1;
    if constexpr (N & X86_OF) f.of = x86_msb<T>(T(r ^ a));
    if constexpr (N & X86_AF) f.af = 0;
    x86_result<N, T>(f, r);
    return r;
}

}  // namespace nue::legacy::x86
