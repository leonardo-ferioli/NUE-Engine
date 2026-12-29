// Lanes of one kind of number made from another: to whole ones and from them, between half, single and double. The scalar forms are those of float.h.
#pragma once
#include "nue_legacy/arm/a64/simd/number.h"

namespace nue::legacy::arm {

// ---- frint: to a whole number that stays floating point. fcvt: to an integer of the lane's size, `behind` of its bits behind the point; what does not fit becomes the
// nearest one that does, and NaN 0. scvtf, ucvtf: from an integer
#if A64_FLOAT_STATUS
template <class F, int N> A64_FN A64Q a64_frint(A64Context& c, A64Q n, A64Rounding how) {
    const A64Lanes<F> x = a64_lanes<F>(n);
    if constexpr (sizeof(F) == 4) return a64_each<F, N>([&](int i) { return a64_frint_s(c, x[i], how); });
    else return a64_each<F, N>([&](int i) { return a64_frint_d(c, x[i], how); });
}
#define A64_TO_INTEGERS(name, is_unsigned)                                                                                                         \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, A64Rounding how, uint32_t behind = 0) {                                \
        const A64Lanes<F> x = a64_lanes<F>(n);                                                                                                     \
        if constexpr (sizeof(F) == 4) return a64_each<uint32_t, N>([&](int i) { return uint32_t(a64_##name##_s<32>(c, x[i], how, behind)); });     \
        else return a64_each<uint64_t, N>([&](int i) { return a64_##name##_d<64>(c, x[i], how, behind); });                                        \
    }
#define A64_FROM_INTEGERS(name, is_unsigned)                                                                                                       \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, uint32_t behind = 0) {                                                 \
        const A64Lanes<A64Unsigned<F>> x = a64_lanes<A64Unsigned<F>>(n);                                                                           \
        if constexpr (sizeof(F) == 4) return a64_each<F, N>([&](int i) { return a64_##name##_s<32>(c, x[i], behind); });                           \
        else return a64_each<F, N>([&](int i) { return a64_##name##_d<64>(c, x[i], behind); });                                                    \
    }
#else
template <class F, int N> A64_FN A64Q a64_frint(A64Context& c, A64Q n, A64Rounding how) {
    const A64Lanes<F> x = a64_numbers<F, N>(c, n);
    if constexpr (sizeof(F) == 4) return a64_keep<F, N>(a64_set::vfrint_s(&c, x, how));
    else return a64_keep<F, N>(a64_set::vfrint_d(&c, x, how));
}
#define A64_TO_INTEGERS(name, is_unsigned)                                                                                                         \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, A64Rounding how, uint32_t behind = 0) {                                \
        const A64Lanes<F> x = a64_numbers<F, N>(c, n);                                                                                             \
        if constexpr (sizeof(F) == 4) return a64_keep<uint32_t, N>(a64_set::vtoint_s(&c, x, how, int(behind), is_unsigned));                       \
        else return a64_keep<uint64_t, N>(a64_set::vtoint_d(&c, x, how, int(behind), is_unsigned));                                                \
    }
#define A64_FROM_INTEGERS(name, is_unsigned)                                                                                                       \
    template <class F, int N> A64_FN A64Q a64_##name(A64Context& c, A64Q n, uint32_t behind = 0) {                                                 \
        const A64Lanes<A64Unsigned<F>> x = a64_lanes<A64Unsigned<F>>(n);                                                                           \
        if constexpr (sizeof(F) == 4) return a64_keep<F, N>(a64_set::vfromint_s(&c, x, int(behind), is_unsigned));                                 \
        else return a64_keep<F, N>(a64_set::vfromint_d(&c, x, int(behind), is_unsigned));                                                          \
    }
#endif
A64_TO_INTEGERS(fcvts, 0)
A64_TO_INTEGERS(fcvtu, 1)
A64_FROM_INTEGERS(scvtf, 0)
A64_FROM_INTEGERS(ucvtf, 1)
#undef A64_TO_INTEGERS
#undef A64_FROM_INTEGERS

// ---- fcvtl: the lower half to numbers of twice the size. fcvtn: to numbers of half the size, in the lower half with 0 above them
A64_FN A64Q a64_fcvtl_s_h(A64Context& c, A64Q n) {
    const A64Lanes<uint16_t> x = a64_lanes<uint16_t>(n);
    return a64_each<float, 4>([&](int i) { return a64_fcvt_s_h(c, x[i]); });
}
A64_FN A64Q a64_fcvtl_d_s(A64Context& c, A64Q n) {
    const A64Lanes<float> x = a64_lanes<float>(n);
    return a64_each<double, 2>([&](int i) { return a64_fcvt_d_s(c, x[i]); });
}
A64_FN A64Q a64_fcvtn_h_s(A64Context& c, A64Q n) {
    const A64Lanes<float> x = a64_lanes<float>(n);
    return a64_each<uint16_t, 4>([&](int i) { return a64_fcvt_h_s(c, x[i]); });
}
A64_FN A64Q a64_fcvtn_s_d(A64Context& c, A64Q n) {
    const A64Lanes<double> x = a64_lanes<double>(n);
    return a64_each<float, 2>([&](int i) { return a64_fcvt_s_d(c, x[i]); });
}
// fcvtxn: to the odd neighbour, so that a second rounding to a half comes out right.
#if A64_FLOAT_STATUS
A64_FN float a64_fcvtx_s_d(A64Context& c, double n) {
    uint32_t status = 0;
    const uint32_t r = a64_exact::convert_to_odd(a64_bits(n), c.fpcr, status);
    c.fpsr |= status;
    return __builtin_bit_cast(float, r);
}
#else
A64_FN float a64_fcvtx_s_d(A64Context& c, double n) { return a64_set::simd_d2s_odd(&c, a64_unknown(c, n)); }
#endif
A64_FN A64Q a64_fcvtxn_s_d(A64Context& c, A64Q n) {
    const A64Lanes<double> x = a64_lanes<double>(n);
    return a64_each<float, 2>([&](int i) { return a64_fcvtx_s_d(c, x[i]); });
}

}  // namespace nue::legacy::arm
