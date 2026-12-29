// Whole numbers in lanes: arithmetic, comparison, shifts, the forms that widen and narrow, sums over a register. Nothing here saturates (saturate.h) or touches the
// context. The type of a lane says whether a number has a sign: a64_max<int8_t, 16> is smax v.16b, a64_max<uint8_t, 16> umax.
//
// The long functions take the lower half of their operands and give a whole register; the narrow ones take a whole register and give the lower half with 0 above it.
#pragma once
#include "nue_legacy/arm/a64/simd/lanes.h"

namespace nue::legacy::arm {

// ---- lane by lane
#define A64_TWO(name, T, ...) \
    template <class T, int N> A64_FN A64Q name(A64Q n, A64Q m) { const A64Lanes<T> x = a64_lanes<T>(n), y = a64_lanes<T>(m); return a64_keep<T, N>((A64Lanes<T>)(__VA_ARGS__)); }
A64_TWO(a64_add, U, x + y)                                                                  // U: sums and products are the same with and without a sign, and they wrap
A64_TWO(a64_sub, U, x - y)
A64_TWO(a64_mul, U, x * y)
A64_TWO(a64_max, T, __builtin_elementwise_max(x, y))
A64_TWO(a64_min, T, __builtin_elementwise_min(x, y))
A64_TWO(a64_hadd, T, (x & y) + ((x ^ y) >> a64_all<T>(1)))                                  // the sum has one bit more than a lane; these ways it is never formed
A64_TWO(a64_rhadd, T, (x | y) - ((x ^ y) >> a64_all<T>(1)))
A64_TWO(a64_hsub, T, ((x ^ y) >> a64_all<T>(1)) - (~x & y))
A64_TWO(a64_abd, T, (A64Lanes<A64Unsigned<T>>)__builtin_elementwise_max(x, y) - (A64Lanes<A64Unsigned<T>>)__builtin_elementwise_min(x, y))
A64_TWO(a64_cmeq, T, x == y)                                                                // all bits of a lane where it holds, none where not
A64_TWO(a64_cmge, T, x >= y)                                                                // without a sign: cmhs and cmhi
A64_TWO(a64_cmgt, T, x > y)
A64_TWO(a64_cmtst, T, (x & y) != A64Lanes<T>{})
#undef A64_TWO
template <class U, int N> A64_FN A64Q a64_mla(A64Q d, A64Q n, A64Q m) { return a64_keep<U, N>(a64_lanes<U>(d) + a64_lanes<U>(n) * a64_lanes<U>(m)); }
template <class U, int N> A64_FN A64Q a64_mls(A64Q d, A64Q n, A64Q m) { return a64_keep<U, N>(a64_lanes<U>(d) - a64_lanes<U>(n) * a64_lanes<U>(m)); }
template <class T, int N> A64_FN A64Q a64_aba(A64Q d, A64Q n, A64Q m) { return a64_add<A64Unsigned<T>, N>(d, a64_abd<T, N>(n, m)); }
template <class U, int N> A64_FN A64Q a64_neg(A64Q n) { return a64_keep<U, N>(A64Lanes<U>{} - a64_lanes<U>(n)); }
template <class T, int N> A64_FN A64Q a64_abs(A64Q n) { return a64_keep<T, N>(__builtin_elementwise_abs(a64_lanes<T>(n))); }      // the smallest number stays what it is

// Products of polynomials over one bit: no carries. pmul keeps the lower half, pmull (below) all of it.
template <class U> A64_FN A64Lanes<U> a64_without_carries(A64Lanes<U> x, A64Lanes<U> y) {      // y has at most 8 bits
    A64Lanes<U> r{};
    for (int bit = 0; bit < 8; ++bit) r ^= (x << a64_all<U>(U(bit))) & (A64Lanes<U>{} - ((y >> a64_all<U>(U(bit))) & a64_all<U>(1)));
    return r;
}
template <class U, int N> A64_FN A64Q a64_pmul(A64Q n, A64Q m) { return a64_keep<U, N>(a64_without_carries<U>(a64_lanes<U>(n), a64_lanes<U>(m))); }

// ---- bits of a lane counted and turned round
template <class U, int N> A64_FN A64Q a64_clz(A64Q n) {
    const A64Lanes<U> x = a64_lanes<U>(n);
    A64Lanes<U> r{};
    for (int i = 0; i < N; ++i) r[i] = U(x[i] ? __builtin_clzll(uint64_t(x[i]) << (64 - kA64Bits<U>)) : kA64Bits<U>);
    return (A64Q)r;
}
template <class T, int N> A64_FN A64Q a64_cls(A64Q n) {                                      // the bits after the first that are equal to it
    using U = A64Unsigned<T>;
    const A64Lanes<T> x = a64_lanes<T>(n);
    return a64_keep<U, N>(a64_lanes<U>(a64_clz<U, N>((A64Q)(x ^ (x >> a64_all<T>(1))))) - a64_all<U>(1));
}
template <int N> A64_FN A64Q a64_cnt(A64Q n) {
    A64Lanes<uint8_t> x = a64_lanes<uint8_t>(n);
    x -= (x >> a64_all<uint8_t>(1)) & a64_all<uint8_t>(0x55);
    x = (x & a64_all<uint8_t>(0x33)) + ((x >> a64_all<uint8_t>(2)) & a64_all<uint8_t>(0x33));
    return a64_keep<uint8_t, N>((x + (x >> a64_all<uint8_t>(4))) & a64_all<uint8_t>(0x0F));
}
template <int N> A64_FN A64Q a64_rbit(A64Q n) {
    A64Lanes<uint8_t> x = a64_lanes<uint8_t>(n);
    x = (x >> a64_all<uint8_t>(4)) | (x << a64_all<uint8_t>(4));
    x = ((x >> a64_all<uint8_t>(2)) & a64_all<uint8_t>(0x33)) | ((x & a64_all<uint8_t>(0x33)) << a64_all<uint8_t>(2));
    return a64_keep<uint8_t, N>(((x >> a64_all<uint8_t>(1)) & a64_all<uint8_t>(0x55)) | ((x & a64_all<uint8_t>(0x55)) << a64_all<uint8_t>(1)));
}

// ---- shifts by a number: shl from 0 to bits - 1, those to the right from 1 to bits
template <class T> A64_FN A64Lanes<T> a64_down(A64Lanes<T> x, int by) {                      // by the whole lane leaves its sign, or nothing
    if (by < kA64Bits<T>) return x >> a64_all<T>(T(by));
    return kA64HasSign<T> ? A64Lanes<T>(x >> a64_all<T>(T(kA64Bits<T> - 1))) : A64Lanes<T>{};
}
// Half of the last bit that stays is added first; the sum may have a bit more than the lane, so what is added is the last bit that goes.
template <class T> A64_FN A64Lanes<T> a64_down_rounded(A64Lanes<T> x, int by) { return a64_down<T>(x, by) + ((x >> a64_all<T>(T(by - 1))) & a64_all<T>(1)); }
template <class U, int N> A64_FN A64Q a64_shl(A64Q n, int by) { return a64_keep<U, N>(a64_lanes<U>(n) << a64_all<U>(U(by))); }
template <class T, int N> A64_FN A64Q a64_shr(A64Q n, int by) { return a64_keep<T, N>(a64_down<T>(a64_lanes<T>(n), by)); }
template <class T, int N> A64_FN A64Q a64_rshr(A64Q n, int by) { return a64_keep<T, N>(a64_down_rounded<T>(a64_lanes<T>(n), by)); }
template <class T, int N> A64_FN A64Q a64_sra(A64Q d, A64Q n, int by) { return a64_add<A64Unsigned<T>, N>(d, a64_shr<T, N>(n, by)); }
template <class T, int N> A64_FN A64Q a64_rsra(A64Q d, A64Q n, int by) { return a64_add<A64Unsigned<T>, N>(d, a64_rshr<T, N>(n, by)); }
template <class U, int N> A64_FN A64Q a64_sri(A64Q d, A64Q n, int by) {                      // the bits above come from d
    const A64Lanes<U> mask = a64_down<U>(a64_all<U>(U(~U(0))), by);
    return a64_keep<U, N>((a64_lanes<U>(d) & ~mask) | a64_down<U>(a64_lanes<U>(n), by));
}
template <class U, int N> A64_FN A64Q a64_sli(A64Q d, A64Q n, int by) {
    const A64Lanes<U> mask = a64_all<U>(U(U(~U(0)) << by));
    return a64_keep<U, N>((a64_lanes<U>(d) & ~mask) | (a64_lanes<U>(n) << a64_all<U>(U(by))));
}
// Shifts by a register: the lowest byte of each lane of m, a number with a sign, and below 0 it goes to the right. No lane is ever shifted by its whole width.
template <class T> struct A64Shift {
    A64Lanes<A64Signed<T>> by, right, beyond;                                               // the number; where it is below 0; where it is the width of a lane or more, either way
    A64Lanes<A64Unsigned<T>> left_by, right_by;                                              // cut to what a lane can be shifted by
};
template <class T> A64_FN A64Shift<T> a64_shift_by(A64Q m) {
    using U = A64Unsigned<T>;
    using S = A64Signed<T>;
    constexpr int rest = kA64Bits<T> - 8;
    A64Shift<T> r;
    r.by = (a64_lanes<S>(m) << a64_all<S>(S(rest))) >> a64_all<S>(S(rest));
    r.right = (A64Lanes<S>)(r.by < A64Lanes<S>{});
    const A64Lanes<U> size = a64_choose<U>(r.right, A64Lanes<U>{} - (A64Lanes<U>)r.by, (A64Lanes<U>)r.by);
    r.beyond = (A64Lanes<S>)(size >= a64_all<U>(U(kA64Bits<T>)));
    r.left_by = size & a64_all<U>(U(kA64Bits<T> - 1));
    r.right_by = a64_choose<U>(r.beyond, a64_all<U>(U(kA64Bits<T> - 1)), size);
    return r;
}
template <class T> A64_FN A64Lanes<T> a64_shifted_left(A64Lanes<T> x, const A64Shift<T>& s) {
    using U = A64Unsigned<T>;
    return (A64Lanes<T>)(((A64Lanes<U>)x << s.left_by) & ~(A64Lanes<U>)s.beyond);
}
template <class T> A64_FN A64Lanes<T> a64_shifted_right(A64Lanes<T> x, const A64Shift<T>& s, bool rounded) {
    using U = A64Unsigned<T>;
    if (!rounded) {
        const A64Lanes<T> r = x >> (A64Lanes<T>)s.right_by;                                  // of a number with a sign, by its width or more: the sign
        return kA64HasSign<T> ? r : A64Lanes<T>((A64Lanes<U>)r & ~(A64Lanes<U>)s.beyond);
    }
    const A64Lanes<U> size = A64Lanes<U>{} - (A64Lanes<U>)s.by;                              // here from 1 to 128
    const A64Lanes<T> one = a64_all<T>(1), most = x >> (A64Lanes<T>)((size - a64_all<U>(1)) & a64_all<U>(U(kA64Bits<T> - 1)));
    return (A64Lanes<T>)((A64Lanes<U>)((most >> one) + (most & one)) & (A64Lanes<U>)(size <= a64_all<U>(U(kA64Bits<T>))));
}
template <class T, int N> A64_FN A64Q a64_shlv(A64Q n, A64Q m) {                             // sshl, ushl
    const A64Shift<T> s = a64_shift_by<T>(m);
    const A64Lanes<T> x = a64_lanes<T>(n);
    return a64_keep<T, N>(a64_choose<T>(s.right, a64_shifted_right<T>(x, s, false), a64_shifted_left<T>(x, s)));
}
template <class T, int N> A64_FN A64Q a64_rshlv(A64Q n, A64Q m) {                            // srshl, urshl
    const A64Shift<T> s = a64_shift_by<T>(m);
    const A64Lanes<T> x = a64_lanes<T>(n);
    return a64_keep<T, N>(a64_choose<T>(s.right, a64_shifted_right<T>(x, s, true), a64_shifted_left<T>(x, s)));
}

// ---- long: from the lower half of n and m, lanes of twice the size
template <class T, int... I> A64_FN A64Lanes<A64Wide<T>> a64_widened(A64Q v, std::integer_sequence<int, I...>) {
    return __builtin_convertvector(__builtin_shufflevector(a64_lanes<T>(v), a64_lanes<T>(v), I...), A64Lanes<A64Wide<T>>);
}
template <class T> A64_FN A64Lanes<A64Wide<T>> a64_long(A64Q v) { return a64_widened<T>(v, std::make_integer_sequence<int, kA64All<T> / 2>{}); }
template <class T> A64_FN A64Q a64_shll(A64Q n, int by) { using U = A64Unsigned<A64Wide<T>>; return (A64Q)((A64Lanes<U>)a64_long<T>(n) << a64_all<U>(U(by))); }     // sshll, ushll, shll
template <class T> A64_FN A64Q a64_addl(A64Q n, A64Q m) { return (A64Q)(a64_long<T>(n) + a64_long<T>(m)); }
template <class T> A64_FN A64Q a64_subl(A64Q n, A64Q m) { return (A64Q)(a64_long<T>(n) - a64_long<T>(m)); }
template <class T> A64_FN A64Q a64_mull(A64Q n, A64Q m) { return (A64Q)(a64_long<T>(n) * a64_long<T>(m)); }
template <class T> A64_FN A64Q a64_abdl(A64Q n, A64Q m) { return (A64Q)a64_long<A64Unsigned<T>>(a64_abd<T, kA64All<T>>(n, m)); }
// addw and subw take a whole register for n.
template <class T> A64_FN A64Q a64_addw(A64Q n, A64Q m) { using U = A64Unsigned<A64Wide<T>>; return a64_add<U, kA64All<U>>(n, (A64Q)a64_long<T>(m)); }
template <class T> A64_FN A64Q a64_subw(A64Q n, A64Q m) { using U = A64Unsigned<A64Wide<T>>; return a64_sub<U, kA64All<U>>(n, (A64Q)a64_long<T>(m)); }
template <class T> A64_FN A64Q a64_mlal(A64Q d, A64Q n, A64Q m) { using U = A64Unsigned<A64Wide<T>>; return a64_add<U, kA64All<U>>(d, a64_mull<T>(n, m)); }
template <class T> A64_FN A64Q a64_mlsl(A64Q d, A64Q n, A64Q m) { using U = A64Unsigned<A64Wide<T>>; return a64_sub<U, kA64All<U>>(d, a64_mull<T>(n, m)); }
template <class T> A64_FN A64Q a64_abal(A64Q d, A64Q n, A64Q m) { using U = A64Unsigned<A64Wide<T>>; return a64_add<U, kA64All<U>>(d, a64_abdl<T>(n, m)); }
A64_FN A64Q a64_pmull(A64Q n, A64Q m) { return (A64Q)a64_without_carries<uint16_t>(a64_long<uint8_t>(n), a64_long<uint8_t>(m)); }
// pmull of one lane of 64 bits, which has all 128 of its product: four bits of m at a time.
inline A64Q a64_pmull64(uint64_t n, uint64_t m) {
    A64Q some[16] = {0, n};
    for (int k = 2; k < 16; k += 2) some[k] = some[k / 2] << 1, some[k + 1] = some[k] ^ n;
    A64Q r = 0;
    for (int at = 60; at >= 0; at -= 4) r = r << 4 ^ some[m >> at & 15];
    return r;
}

// ---- narrow: T is the type of the result, and stands there twice as often as in the operand
constexpr int a64_xtn_at(int i, int all, int) { return i < all / 2 ? 2 * i : all; }
template <class T> A64_FN A64Q a64_xtn(A64Q n) { return a64_permute<T, kA64All<T>, a64_xtn_at>(n, 0, std::make_integer_sequence<int, kA64All<T>>{}); }
template <class T> A64_FN A64Q a64_shrn(A64Q n, int by) { return a64_xtn<T>((A64Q)(a64_lanes<A64Wide<T>>(n) >> a64_all<A64Wide<T>>(A64Wide<T>(by)))); }
template <class T> A64_FN A64Q a64_rshrn(A64Q n, int by) { return a64_xtn<T>((A64Q)a64_down_rounded<A64Wide<T>>(a64_lanes<A64Wide<T>>(n), by)); }
template <class T> A64_FN A64Q a64_addhn(A64Q n, A64Q m) { return a64_shrn<T>(a64_add<A64Wide<T>, kA64All<T> / 2>(n, m), kA64Bits<T>); }        // the upper half of each sum
template <class T> A64_FN A64Q a64_subhn(A64Q n, A64Q m) { return a64_shrn<T>(a64_sub<A64Wide<T>, kA64All<T> / 2>(n, m), kA64Bits<T>); }
template <class T> A64_FN A64Q a64_raddhn(A64Q n, A64Q m) { return a64_rshrn<T>(a64_add<A64Wide<T>, kA64All<T> / 2>(n, m), kA64Bits<T>); }
template <class T> A64_FN A64Q a64_rsubhn(A64Q n, A64Q m) { return a64_rshrn<T>(a64_sub<A64Wide<T>, kA64All<T> / 2>(n, m), kA64Bits<T>); }

// ---- neighbours, first those of n and then those of m
template <class T, int N> A64_FN A64Q a64_addp(A64Q n, A64Q m) { return a64_add<T, N>(a64_uzp1<T, N>(n, m), a64_uzp2<T, N>(n, m)); }
template <class T, int N> A64_FN A64Q a64_maxp(A64Q n, A64Q m) { return a64_max<T, N>(a64_uzp1<T, N>(n, m), a64_uzp2<T, N>(n, m)); }
template <class T, int N> A64_FN A64Q a64_minp(A64Q n, A64Q m) { return a64_min<T, N>(a64_uzp1<T, N>(n, m), a64_uzp2<T, N>(n, m)); }
template <class T, int N> A64_FN A64Q a64_addlp(A64Q n) {                                    // the sums are twice as wide: saddlp, uaddlp
    using W = A64Wide<T>;
    const A64Lanes<W> x = a64_lanes<W>(n), by = a64_all<W>(W(kA64Bits<T>));
    return a64_keep<W, N / 2>(((x << by) >> by) + (x >> by));
}
template <class T, int N> A64_FN A64Q a64_adalp(A64Q d, A64Q n) { using U = A64Unsigned<A64Wide<T>>; return a64_add<U, N / 2>(d, a64_addlp<T, N>(n)); }

// ---- a whole register in one number
template <class U, int N> A64_FN A64Q a64_addv(A64Q n) { return A64Unsigned<U>(__builtin_reduce_add(a64_lanes<U>(a64_keep<U, N>(a64_lanes<U>(n))))); }
template <class T, int N> A64_FN A64Q a64_addlv(A64Q n) { return a64_addv<A64Unsigned<A64Wide<T>>, N / 2>(a64_addlp<T, N>(n)); }
template <class T, int N> A64_FN A64Q a64_maxv(A64Q n) { return A64Unsigned<T>(__builtin_reduce_max(a64_take<T, N>(n))); }
template <class T, int N> A64_FN A64Q a64_minv(A64Q n) { return A64Unsigned<T>(__builtin_reduce_min(a64_take<T, N>(n))); }

}  // namespace nue::legacy::arm
