// A vector register as lanes, and what only moves them: copies, permutes, tables, the choice of bits.
//
// A register is the 128-bit number of the context (c.v[n]); every function here takes registers by value and gives the whole new register back. <uint8_t, 8> is the
// arrangement 8b of the manual: the type of a lane and how many there are. What lies above them is 0 in the result, as every write of 64 bits or fewer does it, and is
// never looked at in an operand. One lane is the scalar form.
#pragma once
#include "nue_legacy/arm/a64/context.h"

#include <utility>
#if defined(__SSSE3__)
#include <tmmintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

#define A64_FN [[gnu::always_inline]] inline

namespace nue::legacy::arm {

typedef unsigned __int128 A64Q;

// The kinds of lanes: 16 bytes of them, the whole number of the same size with and without a sign, and what the long forms make of one.
template <class T> struct A64Kind;
#define A64_KIND(T, U, S, W) \
    template <> struct A64Kind<T> { typedef T Lanes __attribute__((vector_size(16))); using Unsigned = U; using Signed = S; using Wide = W; };
A64_KIND(uint8_t, uint8_t, int8_t, uint16_t)
A64_KIND(int8_t, uint8_t, int8_t, int16_t)
A64_KIND(uint16_t, uint16_t, int16_t, uint32_t)
A64_KIND(int16_t, uint16_t, int16_t, int32_t)
A64_KIND(uint32_t, uint32_t, int32_t, uint64_t)
A64_KIND(int32_t, uint32_t, int32_t, int64_t)
A64_KIND(uint64_t, uint64_t, int64_t, void)
A64_KIND(int64_t, uint64_t, int64_t, void)
A64_KIND(float, uint32_t, int32_t, double)
A64_KIND(double, uint64_t, int64_t, void)
#undef A64_KIND
template <class T> using A64Lanes = typename A64Kind<T>::Lanes;
template <class T> using A64Unsigned = typename A64Kind<T>::Unsigned;
template <class T> using A64Signed = typename A64Kind<T>::Signed;
template <class T> using A64Wide = typename A64Kind<T>::Wide;
template <class T> inline constexpr int kA64Bits = int(sizeof(T)) * 8;
template <class T> inline constexpr bool kA64HasSign = T(-1) < T(0);
template <class T> inline constexpr int kA64All = 16 / int(sizeof(T));                      // lanes in a whole register

template <class T> A64_FN A64Lanes<T> a64_lanes(A64Q v) { return (A64Lanes<T>)v; }
template <class T> A64_FN A64Lanes<T> a64_all(T value) { return A64Lanes<T>{} + value; }     // of whole numbers: a sum with 0 is not for others

// The first N lanes, and 0 above them.
template <class T, int N> A64_FN A64Q a64_keep(A64Lanes<T> v) {
    constexpr int bytes = N * int(sizeof(T));
    if constexpr (bytes == 16) return (A64Q)v;
    else if constexpr (bytes == 8) return (A64Q)__builtin_shufflevector((A64Lanes<uint64_t>)v, A64Lanes<uint64_t>{}, 0, 2);
    else if constexpr (bytes == 4) return (A64Q)__builtin_shufflevector((A64Lanes<uint32_t>)v, A64Lanes<uint32_t>{}, 0, 4, 5, 6);
    else return (A64Q)((A64Lanes<A64Unsigned<T>>)v & A64Lanes<A64Unsigned<T>>{A64Unsigned<T>(~A64Unsigned<T>(0))});
}
// The operand of a function that looks at all lanes for an exception (saturation, NaN): the lower 64 bits twice, or a single lane among zeros, so that what lies above
// the arrangement has no say.
template <class T, int N> A64_FN A64Lanes<T> a64_take(A64Q v) {
    if constexpr (N * sizeof(T) == 16) return a64_lanes<T>(v);
    else if constexpr (N * sizeof(T) == 8) return (A64Lanes<T>)__builtin_shufflevector(a64_lanes<uint64_t>(v), a64_lanes<uint64_t>(v), 0, 0);
    else return a64_lanes<T>(a64_keep<T, N>(a64_lanes<T>(v)));
}
template <class T, class M> A64_FN A64Lanes<T> a64_choose(M mask, A64Lanes<T> yes, A64Lanes<T> no) {
    using U = A64Lanes<A64Unsigned<T>>;
    return (A64Lanes<T>)(((U)yes & (U)mask) | ((U)no & ~(U)mask));
}

// ---- halves. The forms with a 2 in their name read a64_high(v), and write a64_join(old, result)
A64_FN A64Q a64_low(A64Q v) { return a64_keep<uint64_t, 1>(a64_lanes<uint64_t>(v)); }
A64_FN A64Q a64_high(A64Q v) { return (A64Q)__builtin_shufflevector(a64_lanes<uint64_t>(v), A64Lanes<uint64_t>{}, 1, 2); }
A64_FN A64Q a64_join(A64Q low, A64Q high) { return (A64Q)__builtin_shufflevector(a64_lanes<uint64_t>(low), a64_lanes<uint64_t>(high), 0, 2); }

// ---- single lanes: umov and smov, ins, dup
template <class T> A64_FN T a64_lane(A64Q v, int i) { return a64_lanes<T>(v)[i]; }
template <class T> A64_FN A64Q a64_with(A64Q v, int i, T value) {
    A64Lanes<T> r = a64_lanes<T>(v);
    r[i] = value;
    return (A64Q)r;
}
template <class T, int N> A64_FN A64Q a64_dup(T value) { return a64_keep<T, N>(a64_all<T>(value)); }
template <class T, int N = kA64All<T>> A64_FN A64Q a64_dup_lane(A64Q v, int i) { return a64_dup<T, N>(a64_lane<T>(v, i)); }

// ---- permutes: At(i, all, used) says which lane of the pair n, m stands in lane i, m counted from `all`, when `used` lanes make an operand
template <class T, int N, int (*At)(int, int, int), int... I> A64_FN A64Q a64_permute(A64Q n, A64Q m, std::integer_sequence<int, I...>) {
    return a64_keep<T, N>((A64Lanes<T>)__builtin_shufflevector(a64_lanes<T>(n), a64_lanes<T>(m), At(I, kA64All<T>, N)...));
}
#define A64_PERMUTE(name, at)                                                                                                                      \
    constexpr int name##_at(int i, [[maybe_unused]] int all, [[maybe_unused]] int used) { return at; }                                             \
    template <class T, int N> A64_FN A64Q name(A64Q n, A64Q m) { return a64_permute<T, N, name##_at>(n, m, std::make_integer_sequence<int, kA64All<T>>{}); }
A64_PERMUTE(a64_zip1, i / 2 + (i & 1) * all)
A64_PERMUTE(a64_zip2, used / 2 + i / 2 + (i & 1) * all)
A64_PERMUTE(a64_uzp1, i >= used ? 0 : 2 * i < used ? 2 * i : all + 2 * i - used)
A64_PERMUTE(a64_uzp2, i >= used ? 0 : 2 * i < used ? 2 * i + 1 : all + 2 * i + 1 - used)
A64_PERMUTE(a64_trn1, (i & 1) ? all + i - 1 : i)
A64_PERMUTE(a64_trn2, (i & 1) ? all + i : i + 1)
#undef A64_PERMUTE
// Lanes turned round inside pieces of 64, 32 and 16 bits.
template <int kEach> constexpr int a64_turn_at(int i, int, int) { return i ^ (kEach - 1); }
template <int kBytes, class T, int N> A64_FN A64Q a64_turn(A64Q n) {
    return a64_permute<T, N, a64_turn_at<kBytes / int(sizeof(T))>>(n, n, std::make_integer_sequence<int, kA64All<T>>{});
}
template <class T, int N> A64_FN A64Q a64_rev64(A64Q n) { return a64_turn<8, T, N>(n); }
template <class T, int N> A64_FN A64Q a64_rev32(A64Q n) { return a64_turn<4, T, N>(n); }
template <class T, int N> A64_FN A64Q a64_rev16(A64Q n) { return a64_turn<2, T, N>(n); }
// ext: N bytes from byte kFrom of n with m behind it.
template <int kFrom> constexpr int a64_ext_at(int i, int all, int used) { return kFrom + i < used ? kFrom + i : all + kFrom + i - used; }
template <int kFrom, int N> A64_FN A64Q a64_ext(A64Q n, A64Q m) { return a64_permute<uint8_t, N, a64_ext_at<kFrom>>(n, m, std::make_integer_sequence<int, 16>{}); }

// ---- tbl and tbx: bytes of up to four registers by their number. Beyond them tbl gives 0, and tbx leaves the byte of `old`
A64_FN A64Lanes<uint8_t> a64_bytes_of(A64Q table, A64Lanes<uint8_t> which) {                  // 0 for every number from 16
#if defined(__SSSE3__)
    return (A64Lanes<uint8_t>)_mm_shuffle_epi8((__m128i)table, _mm_adds_epu8((__m128i)which, _mm_set1_epi8(0x70)));
#elif defined(__aarch64__)
    return (A64Lanes<uint8_t>)vqtbl1q_u8((uint8x16_t)table, (uint8x16_t)which);
#else
    const A64Lanes<uint8_t> all = a64_lanes<uint8_t>(table);
    A64Lanes<uint8_t> r{};
    for (int i = 0; i < 16; ++i) r[i] = which[i] < 16 ? all[which[i] & 15] : uint8_t(0);
    return r;
#endif
}
template <class... Table> A64_FN A64Lanes<uint8_t> a64_looked_up(A64Q which, Table... table) {
    A64Lanes<uint8_t> r{}, number = a64_lanes<uint8_t>(which);
    ((r |= a64_bytes_of(table, number), number -= a64_all<uint8_t>(16)), ...);
    return r;
}
template <int N, class... Table> A64_FN A64Q a64_tbl(A64Q which, Table... table) { return a64_keep<uint8_t, N>(a64_looked_up(which, table...)); }
template <int N, class... Table> A64_FN A64Q a64_tbx(A64Q old, A64Q which, Table... table) {
    const auto beyond = a64_lanes<uint8_t>(which) >= a64_all<uint8_t>(uint8_t(16 * sizeof...(Table)));
    return a64_keep<uint8_t, N>(a64_choose<uint8_t>(beyond, a64_lanes<uint8_t>(old), a64_looked_up(which, table...)));
}

// ---- bits. bsl, bit and bif are the same choice with their registers in other places
A64_FN A64Q a64_and(A64Q n, A64Q m) { return (A64Q)(a64_lanes<uint64_t>(n) & a64_lanes<uint64_t>(m)); }
A64_FN A64Q a64_bic(A64Q n, A64Q m) { return (A64Q)(a64_lanes<uint64_t>(n) & ~a64_lanes<uint64_t>(m)); }
A64_FN A64Q a64_orr(A64Q n, A64Q m) { return (A64Q)(a64_lanes<uint64_t>(n) | a64_lanes<uint64_t>(m)); }
A64_FN A64Q a64_orn(A64Q n, A64Q m) { return (A64Q)(a64_lanes<uint64_t>(n) | ~a64_lanes<uint64_t>(m)); }
A64_FN A64Q a64_eor(A64Q n, A64Q m) { return (A64Q)(a64_lanes<uint64_t>(n) ^ a64_lanes<uint64_t>(m)); }
A64_FN A64Q a64_not(A64Q n) { return (A64Q)~a64_lanes<uint64_t>(n); }
A64_FN A64Q a64_bsl(A64Q mask, A64Q yes, A64Q no) { return (A64Q)a64_choose<uint64_t>(a64_lanes<uint64_t>(mask), a64_lanes<uint64_t>(yes), a64_lanes<uint64_t>(no)); }

}  // namespace nue::legacy::arm
