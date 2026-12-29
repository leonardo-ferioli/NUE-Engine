// Whole numbers in lanes that stop at the largest and the smallest number of their type. Whenever one of them does, QC (bit 27 of FPSR) is set and stays until the
// guest writes FPSR. Only the lanes of the arrangement count for it: `sqadd v0.8b` says nothing about the upper half of its operands, `sqadd b0` nothing about 15 lanes.
//
// Two results are compared, the one that stops and the one that wraps: where they differ a lane stopped.
#pragma once
#include "nue_legacy/arm/a64/simd/integer.h"

#include <limits>

namespace nue::legacy::arm {

inline constexpr uint64_t kA64Saturated = 1u << 27;
template <class V> A64_FN void a64_note(A64Context& c, V stopped) {                          // any bit
    if (__builtin_reduce_or((A64Lanes<uint64_t>)stopped)) [[unlikely]] c.fpsr |= kA64Saturated;
}
template <class T> A64_FN A64Lanes<T> a64_limit(A64Lanes<T> x) {                             // the largest number, or for lanes below 0 the smallest
    const A64Lanes<T> top = a64_all<T>(std::numeric_limits<T>::max());
    return kA64HasSign<T> ? A64Lanes<T>((x >> a64_all<T>(T(kA64Bits<T> - 1))) ^ top) : top;
}

// ---- lane by lane: sqadd uqadd, sqsub uqsub, suqadd usqadd, sqneg sqabs
template <class T, int N> A64_FN A64Q a64_qadd(A64Context& c, A64Q n, A64Q m) {
    using U = A64Lanes<A64Unsigned<T>>;
    const A64Lanes<T> x = a64_take<T, N>(n), y = a64_take<T, N>(m), r = __builtin_elementwise_add_sat(x, y);
    a64_note(c, (U)r ^ ((U)x + (U)y));
    return a64_keep<T, N>(r);
}
template <class T, int N> A64_FN A64Q a64_qsub(A64Context& c, A64Q n, A64Q m) {
    using U = A64Lanes<A64Unsigned<T>>;
    const A64Lanes<T> x = a64_take<T, N>(n), y = a64_take<T, N>(m), r = __builtin_elementwise_sub_sat(x, y);
    a64_note(c, (U)r ^ ((U)x - (U)y));
    return a64_keep<T, N>(r);
}
// T is the type of the register that is added to; the other operand is of the other type. suqadd can only stop at the top, usqadd at both ends.
template <class T, int N> A64_FN A64Q a64_qadd_other(A64Context& c, A64Q d, A64Q n) {
    using U = A64Unsigned<T>;
    using S = A64Signed<T>;
    const A64Lanes<U> x = a64_take<U, N>(d), y = a64_take<U, N>(n), sum = x + y;
    A64Lanes<U> stopped, r;
    if constexpr (kA64HasSign<T>) {
        stopped = (A64Lanes<U>)((A64Lanes<S>)sum < (A64Lanes<S>)x);
        r = a64_choose<U>(stopped, a64_all<U>(U(std::numeric_limits<S>::max())), sum);
    } else {
        const A64Lanes<U> down = (A64Lanes<U>)((A64Lanes<S>)y < A64Lanes<S>{});
        stopped = a64_choose<U>(down, (A64Lanes<U>)(sum > x), (A64Lanes<U>)(sum < x));
        r = a64_choose<U>(stopped, ~down, sum);
    }
    a64_note(c, stopped);
    return a64_keep<U, N>(r);
}
template <class T, int N> A64_FN A64Q a64_qneg(A64Context& c, A64Q n) { return a64_qsub<T, N>(c, 0, n); }
template <class T, int N> A64_FN A64Q a64_qabs(A64Context& c, A64Q n) {
    const A64Lanes<T> size = __builtin_elementwise_abs(a64_take<T, N>(n)), stopped = size >> a64_all<T>(T(kA64Bits<T> - 1));       // the smallest number has no opposite
    a64_note(c, stopped);
    return a64_keep<T, N>(size ^ stopped);
}

// ---- shifts to the left. sqshl uqshl by a number; sqshlu, whose operand has a sign and whose result has none (T is that of the result)
template <class T, int N> A64_FN A64Q a64_qshl(A64Context& c, A64Q n, int by) {
    using U = A64Unsigned<T>;
    const A64Lanes<T> x = a64_take<T, N>(n), r = (A64Lanes<T>)((A64Lanes<U>)x << a64_all<U>(U(by)));
    const auto stopped = (r >> a64_all<T>(T(by))) != x;
    a64_note(c, stopped);
    return a64_keep<T, N>(a64_choose<T>(stopped, a64_limit<T>(x), r));
}
template <class U, int N> A64_FN A64Q a64_qshlu(A64Context& c, A64Q n, int by) {
    using S = A64Signed<U>;
    const A64Lanes<U> x = a64_take<U, N>(n), r = x << a64_all<U>(U(by)), below = (A64Lanes<U>)((A64Lanes<S>)x < A64Lanes<S>{});
    const A64Lanes<U> stopped = (A64Lanes<U>)((r >> a64_all<U>(U(by))) != x) | below;
    a64_note(c, stopped);
    return a64_keep<U, N>(a64_choose<U>(stopped, ~below, r));
}
// By a register: sqshl uqshl, sqrshl uqrshl. To the right nothing can stop.
template <class T, int N, bool kRounded> A64_FN A64Q a64_qshift(A64Context& c, A64Q n, A64Q m) {
    using U = A64Unsigned<T>;
    const A64Shift<T> s = a64_shift_by<T>(a64_keep<T, N>(a64_lanes<T>(m)));
    const A64Lanes<T> x = a64_take<T, N>(n), left = a64_shifted_left<T>(x, s);
    const auto lost = a64_choose<U>(s.beyond, (A64Lanes<U>)(x != A64Lanes<T>{}), (A64Lanes<U>)((left >> (A64Lanes<T>)s.left_by) != x));
    const A64Lanes<U> stopped = lost & ~(A64Lanes<U>)s.right;
    a64_note(c, stopped);
    return a64_keep<T, N>(a64_choose<T>(s.right, a64_shifted_right<T>(x, s, kRounded), a64_choose<T>(stopped, a64_limit<T>(x), left)));
}
template <class T, int N> A64_FN A64Q a64_qshlv(A64Context& c, A64Q n, A64Q m) { return a64_qshift<T, N, false>(c, n, m); }
template <class T, int N> A64_FN A64Q a64_qrshlv(A64Context& c, A64Q n, A64Q m) { return a64_qshift<T, N, true>(c, n, m); }

// ---- products: the upper half of twice the product, and twice the product. Both stop only for the smallest number times itself
template <class T, bool kRounded> A64_FN A64Q a64_upper_products(A64Q n, A64Q m) {           // of the lower half of the lanes, each in one of twice the size
    using W = A64Wide<T>;
    const A64Lanes<W> p = a64_long<T>(n) * a64_long<T>(m);
    return (A64Q)((kRounded ? A64Lanes<W>(p + a64_all<W>(W(W(1) << (kA64Bits<T> - 2)))) : p) >> a64_all<W>(W(kA64Bits<T> - 1)));
}
template <class T, int N, bool kRounded> A64_FN A64Q a64_upper_product(A64Context& c, A64Q n, A64Q m) {
    const A64Lanes<T> x = a64_take<T, N>(n), y = a64_take<T, N>(m), least = a64_all<T>(std::numeric_limits<T>::min());
    const auto stopped = (A64Lanes<T>)(x == least) & (A64Lanes<T>)(y == least);
    a64_note(c, stopped);
    const A64Q r = a64_uzp1<T, kA64All<T>>(a64_upper_products<T, kRounded>((A64Q)x, (A64Q)y), a64_upper_products<T, kRounded>(a64_high((A64Q)x), a64_high((A64Q)y)));
    return a64_keep<T, N>(a64_lanes<T>(r) ^ stopped);                                       // there it is the smallest number, one more than the largest
}
template <class T, int N> A64_FN A64Q a64_qdmulh(A64Context& c, A64Q n, A64Q m) { return a64_upper_product<T, N, false>(c, n, m); }
template <class T, int N> A64_FN A64Q a64_qrdmulh(A64Context& c, A64Q n, A64Q m) { return a64_upper_product<T, N, true>(c, n, m); }
// sqdmull, and sqdmlal and sqdmlsl, which can stop twice: the doubled product first, then the sum with what is there. N: how many results.
template <class T, int N = kA64All<T> / 2> A64_FN A64Q a64_qdmull(A64Context& c, A64Q n, A64Q m) {
    const A64Q p = a64_keep<A64Wide<T>, N>(a64_long<T>(n) * a64_long<T>(m));
    return a64_qadd<A64Wide<T>, N>(c, p, p);
}
template <class T, int N = kA64All<T> / 2> A64_FN A64Q a64_qdmlal(A64Context& c, A64Q d, A64Q n, A64Q m) { return a64_qadd<A64Wide<T>, N>(c, d, a64_qdmull<T, N>(c, n, m)); }
template <class T, int N = kA64All<T> / 2> A64_FN A64Q a64_qdmlsl(A64Context& c, A64Q d, A64Q n, A64Q m) { return a64_qsub<A64Wide<T>, N>(c, d, a64_qdmull<T, N>(c, n, m)); }

// ---- narrow: T is the type of the result, W that of the operand, N the number of results; the upper half is 0
template <class T, class W, int N> A64_FN A64Q a64_fit(A64Context& c, A64Lanes<W> x) {
    A64Lanes<W> r = __builtin_elementwise_min(x, a64_all<W>(W(std::numeric_limits<T>::max())));
    if constexpr (kA64HasSign<W>) r = __builtin_elementwise_max(r, a64_all<W>(W(std::numeric_limits<T>::min())));
    a64_note(c, r ^ x);
    return a64_keep<T, N>(a64_lanes<T>(a64_xtn<T>((A64Q)r)));
}
template <class T, int N = kA64All<T> / 2> A64_FN A64Q a64_qxtn(A64Context& c, A64Q n) { return a64_fit<T, A64Wide<T>, N>(c, a64_take<A64Wide<T>, N>(n)); }        // sqxtn, uqxtn
template <class T, int N = kA64All<T> / 2> A64_FN A64Q a64_qshrn(A64Context& c, A64Q n, int by) {                        // sqshrn, uqshrn
    using W = A64Wide<T>;
    return a64_fit<T, W, N>(c, a64_down<W>(a64_take<W, N>(n), by));
}
template <class T, int N = kA64All<T> / 2> A64_FN A64Q a64_qrshrn(A64Context& c, A64Q n, int by) {                       // sqrshrn, uqrshrn
    using W = A64Wide<T>;
    return a64_fit<T, W, N>(c, a64_down_rounded<W>(a64_take<W, N>(n), by));
}
// From numbers with a sign to numbers without one: sqxtun, sqshrun, sqrshrun.
template <class U, int N = kA64All<U> / 2> A64_FN A64Q a64_qxtun(A64Context& c, A64Q n) { using W = A64Wide<A64Signed<U>>; return a64_fit<U, W, N>(c, a64_take<W, N>(n)); }
template <class U, int N = kA64All<U> / 2> A64_FN A64Q a64_qshrun(A64Context& c, A64Q n, int by) {
    using W = A64Wide<A64Signed<U>>;
    return a64_fit<U, W, N>(c, a64_down<W>(a64_take<W, N>(n), by));
}
template <class U, int N = kA64All<U> / 2> A64_FN A64Q a64_qrshrun(A64Context& c, A64Q n, int by) {
    using W = A64Wide<A64Signed<U>>;
    return a64_fit<U, W, N>(c, a64_down_rounded<W>(a64_take<W, N>(n), by));
}

}  // namespace nue::legacy::arm
