// Floating point in lanes, and the scalar operations that only Advanced SIMD has (fmulx, fabd, frecps, frsqrts, the estimates). How a result comes to be the
// processor's in every mode of FPCR is in float.h: here the same comparison looks at all lanes at once, and one that fails takes only its lane out of the usual path.
//
// <float, 4> <float, 2> <double, 2>, and <float, 1> <double, 1> for the scalar comparisons, which give a mask. A form of 64 bits calculates with its two numbers twice:
// with zeros above, a division would make a NaN there and leave the usual path every time.
#pragma once
#include "nue_legacy/arm/a64/float.h"
#include "nue_legacy/arm/a64/simd/lanes.h"
#if A64_FLOAT_STATUS
#include "nue_legacy/arm/a64/simd/exact.h"
#endif

namespace nue::legacy::arm {

// Lanes that the compiler knows nothing about (float.h says why).
template <class F, int N> A64_FN A64Lanes<F> a64_numbers(const A64Context& c, A64Q v) {
    A64Lanes<F> r = a64_take<F, N>(v);
    A64_HIDE(r);
    return r;
}
template <class F> A64_FN A64Lanes<F> a64_opposite(A64Lanes<F> v) {                           // the sign turned round, of a NaN as well
    using U = A64Unsigned<F>;
    return (A64Lanes<F>)((A64Lanes<U>)v ^ a64_all<U>(U(U(1) << (kA64Bits<F> - 1))));
}
template <class F, int N> A64_FN A64Q a64_fneg(A64Q n) { return a64_keep<F, N>(a64_opposite<F>(a64_lanes<F>(n))); }
template <class F, int N> A64_FN A64Q a64_fabs(A64Q n) { using U = A64Unsigned<F>; return a64_keep<U, N>(a64_lanes<U>(n) & a64_all<U>(U(U(~U(0)) >> 1))); }

// One lane after the other.
template <class F, int N, class Operation> A64_FN A64Q a64_each(const Operation& operation) {
    A64Lanes<F> r{};
    for (int i = 0; i < N; ++i) r[i] = operation(i);
    return (A64Q)r;
}

// ---- the scalar operations that float.h has not
#if A64_FLOAT_STATUS
#define A64_KEEP_FLAGS(operation, ...) uint32_t status = 0; const auto r = a64_exact::operation(__VA_ARGS__, c.fpcr, status); c.fpsr |= status
#define A64_NUMBER_ONE(name, function, exact)                                                                                                      \
    A64_FN float a64_##name##_s(A64Context& c, float n) { A64_KEEP_FLAGS(exact, a64_bits(n)); return __builtin_bit_cast(float, r); }                 \
    A64_FN double a64_##name##_d(A64Context& c, double n) { A64_KEEP_FLAGS(exact, a64_bits(n)); return __builtin_bit_cast(double, r); }
#define A64_NUMBER_TWO(name, op, exact, sign)                                                                                                      \
    A64_FN float a64_##name##_s(A64Context& c, float n, float m) { A64_KEEP_FLAGS(exact, a64_bits(n), a64_bits(m)); return __builtin_bit_cast(float, r); } \
    A64_FN double a64_##name##_d(A64Context& c, double n, double m) { A64_KEEP_FLAGS(exact, a64_bits(n), a64_bits(m)); return __builtin_bit_cast(double, r); }
#else
#define A64_NUMBER_ONE(name, function, exact)                                                                                                      \
    A64_FN float a64_##name##_s(A64Context& c, float n) { return a64_set::function##_s(&c, n); }                                                     \
    A64_FN double a64_##name##_d(A64Context& c, double n) { return a64_set::function##_d(&c, n); }
#define A64_NUMBER_TWO(name, op, exact, sign)                                                                                                      \
    A64_FN float a64_##name##_s(A64Context& c, float n, float m) { return a64_set::op_s(&c, a64_set::op, sign a64_unknown(c, n), a64_unknown(c, m), 0.0f); } \
    A64_FN double a64_##name##_d(A64Context& c, double n, double m) { return a64_set::op_d(&c, a64_set::op, sign a64_unknown(c, n), a64_unknown(c, m), 0.0); }
#endif
A64_NUMBER_TWO(fmulx, FOP_MULX, mulx, )                                                      // infinity times 0 is 2
A64_NUMBER_TWO(fabd, FOP_ABD, abd, )
A64_NUMBER_TWO(frecps, FOP_RECPS, recps, -)                                                  // 2 - n * m, rounded once
A64_NUMBER_TWO(frsqrts, FOP_RSQRTS, rsqrts, -)                                               // (3 - n * m) / 2, rounded once
A64_NUMBER_ONE(frecpe, recpe, recpe)                                                         // estimates, from the table of the manual
A64_NUMBER_ONE(frsqrte, rsqrte, rsqrte)
A64_NUMBER_ONE(frecpx, recpx, recpx)
#undef A64_NUMBER_ONE
#undef A64_NUMBER_TWO

// ---- arithmetic in lanes. a64_fmla<float, 4>(c, d, n, m) is d + n * m and a64_fmls d - n * m, rounded once
#if A64_FLOAT_STATUS
#define A64_NUMBERS(name, op, sign)                                                                                                                \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, A64Q m) {                                                              \
        const A64Lanes<F> x = a64_lanes<F>(n), y = a64_lanes<F>(m);                                                                                \
        if constexpr (sizeof(F) == 4) return a64_each<F, N>([&](int i) { return a64_##name##_s(c, x[i], y[i]); });                                 \
        else return a64_each<F, N>([&](int i) { return a64_##name##_d(c, x[i], y[i]); });                                                          \
    }
template <class F, int N> A64_FN A64Q a64_fmla(A64Context& c, A64Q d, A64Q n, A64Q m) {
    const A64Lanes<F> a = a64_lanes<F>(d), x = a64_lanes<F>(n), y = a64_lanes<F>(m);
    if constexpr (sizeof(F) == 4) return a64_each<F, N>([&](int i) { return a64_fmadd_s(c, x[i], y[i], a[i]); });
    else return a64_each<F, N>([&](int i) { return a64_fmadd_d(c, x[i], y[i], a[i]); });
}
template <class F, int N> A64_FN A64Q a64_fsqrt(A64Context& c, A64Q n) {
    const A64Lanes<F> x = a64_lanes<F>(n);
    if constexpr (sizeof(F) == 4) return a64_each<F, N>([&](int i) { return a64_fsqrt_s(c, x[i]); });
    else return a64_each<F, N>([&](int i) { return a64_fsqrt_d(c, x[i]); });
}
template <class F, int N> A64_FN A64Q a64_fmls(A64Context& c, A64Q d, A64Q n, A64Q m) { return a64_fmla<F, N>(c, d, a64_fneg<F, N>(n), m); }
#else
template <class F> A64_FN A64Lanes<F> a64_calculate(A64Context& c, int op, A64Lanes<F> a, A64Lanes<F> b, A64Lanes<F> d) {
    if constexpr (sizeof(F) == 4) return a64_set::vop_s(&c, op, a, b, d);
    else return a64_set::vop_d(&c, op, a, b, d);
}
#define A64_NUMBERS(name, op, sign)                                                                                                                \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, A64Q m) {                                                              \
        return a64_keep<F, N>(a64_calculate<F>(c, a64_set::op, sign(a64_numbers<F, N>(c, n)), a64_numbers<F, N>(c, m), A64Lanes<F>{}));              \
    }
template <class F, int N> A64_FN A64Q a64_fmla(A64Context& c, A64Q d, A64Q n, A64Q m) {
    return a64_keep<F, N>(a64_calculate<F>(c, a64_set::FOP_MADD, a64_numbers<F, N>(c, d), a64_numbers<F, N>(c, n), a64_numbers<F, N>(c, m)));
}
template <class F, int N> A64_FN A64Q a64_fmls(A64Context& c, A64Q d, A64Q n, A64Q m) {
    return a64_keep<F, N>(a64_calculate<F>(c, a64_set::FOP_MADD, a64_numbers<F, N>(c, d), a64_opposite<F>(a64_numbers<F, N>(c, n)), a64_numbers<F, N>(c, m)));
}
template <class F, int N> A64_FN A64Q a64_fsqrt(A64Context& c, A64Q n) {
    const A64Lanes<F> x = a64_numbers<F, N>(c, n);
    return a64_keep<F, N>(a64_calculate<F>(c, a64_set::FOP_SQRT, x, x, x));
}
#endif
A64_NUMBERS(fadd, FOP_ADD, )
A64_NUMBERS(fsub, FOP_SUB, )
A64_NUMBERS(fmul, FOP_MUL, )
A64_NUMBERS(fdiv, FOP_DIV, )
A64_NUMBERS(fmulx, FOP_MULX, )
A64_NUMBERS(fabd, FOP_ABD, )
A64_NUMBERS(fmax, FOP_MAX, )
A64_NUMBERS(fmin, FOP_MIN, )
A64_NUMBERS(fmaxnm, FOP_MAXNM, )
A64_NUMBERS(fminnm, FOP_MINNM, )
A64_NUMBERS(frecps, FOP_RECPS, a64_opposite<F>)
A64_NUMBERS(frsqrts, FOP_RSQRTS, a64_opposite<F>)
#undef A64_NUMBERS

// ---- estimates in lanes
#define A64_NUMBERS_ONE(name)                                                                                                                      \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n) {                                                                      \
        const A64Lanes<F> x = a64_lanes<F>(n);                                                                                                     \
        if constexpr (sizeof(F) == 4) return a64_each<F, N>([&](int i) { return a64_##name##_s(c, x[i]); });                                       \
        else return a64_each<F, N>([&](int i) { return a64_##name##_d(c, x[i]); });                                                                \
    }
A64_NUMBERS_ONE(frecpe)
A64_NUMBERS_ONE(frsqrte)
#undef A64_NUMBERS_ONE
template <int N> A64_FN A64Q a64_urecpe(A64Q n) {
    const A64Lanes<uint32_t> x = a64_lanes<uint32_t>(n);
    return a64_each<uint32_t, N>([&](int i) { return uint32_t(a64_set::lop(a64_set::LOP_URECPE, 2, x[i], 0, 0)); });
}
template <int N> A64_FN A64Q a64_ursqrte(A64Q n) {
    const A64Lanes<uint32_t> x = a64_lanes<uint32_t>(n);
    return a64_each<uint32_t, N>([&](int i) { return uint32_t(a64_set::lop(a64_set::LOP_URSQRTE, 2, x[i], 0, 0)); });
}

// ---- neighbours, first those of n and then those of m; and the four numbers of a register in one, by pairs
#define A64_NEIGHBOURS(name)                                                                                                                       \
    template <class F, int N> A64_FN A64Q a64_##name##p(A64Context& c, A64Q n, A64Q m) {                                                           \
        using U = A64Unsigned<F>;                                                                                                                  \
        return a64_##name<F, N>(c, a64_uzp1<U, N>(n, m), a64_uzp2<U, N>(n, m));                                                                    \
    }
A64_NEIGHBOURS(fadd)
A64_NEIGHBOURS(fmax)
A64_NEIGHBOURS(fmin)
A64_NEIGHBOURS(fmaxnm)
A64_NEIGHBOURS(fminnm)
#undef A64_NEIGHBOURS
#define A64_IN_ONE(name)                                                                                                                           \
    A64_FN A64Q a64_##name##v(A64Context& c, A64Q n) {                                                                                             \
        const A64Lanes<float> two = a64_lanes<float>(a64_##name##p<float, 2>(c, n, a64_high(n)));                                                  \
        return a64_v(a64_##name##_s(c, two[0], two[1]));                                                                                           \
    }
A64_IN_ONE(fmax)
A64_IN_ONE(fmin)
A64_IN_ONE(fmaxnm)
A64_IN_ONE(fminnm)
#undef A64_IN_ONE

// ---- comparison: all bits of a lane where it holds, none where not, and none with a NaN. The host reads small numbers as 0 when the guest does
#if A64_FLOAT_STATUS
#define A64_RELATION(name, number, relation, sizes)                                                                                                \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, A64Q m) {                                                              \
        using U = A64Unsigned<F>;                                                                                                                  \
        const A64Lanes<U> x = a64_lanes<U>(n), y = a64_lanes<U>(m);                                                                                \
        return a64_each<U, N>([&](int i) {                                                                                                         \
            uint32_t status = 0;                                                                                                                   \
            const bool r = a64_exact::holds<U>(a64_exact::relation, sizes, x[i], y[i], c.fpcr, status);                                            \
            c.fpsr |= status;                                                                                                                      \
            return U(r ? ~U(0) : U(0));                                                                                                            \
        });                                                                                                                                        \
    }
#else
#define A64_RELATION(name, number, relation, sizes)                                                                                                \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, A64Q m) {                                                              \
        const A64Lanes<F> x = a64_numbers<F, N>(c, n), y = a64_numbers<F, N>(c, m);                                                                \
        if constexpr (sizeof(F) == 4) return a64_keep<F, N>((A64Lanes<F>)a64_set::vcmp_s(&c, number, x, y));                                       \
        else return a64_keep<F, N>((A64Lanes<F>)a64_set::vcmp_d(&c, number, x, y));                                                                \
    }
#endif
A64_RELATION(fcmeq, 0, Equal, false)
A64_RELATION(fcmge, 1, GreaterOrEqual, false)
A64_RELATION(fcmgt, 2, Greater, false)
A64_RELATION(facge, 3, GreaterOrEqual, true)                                                 // by size, without their signs
A64_RELATION(facgt, 4, Greater, true)
#undef A64_RELATION

}  // namespace nue::legacy::arm
