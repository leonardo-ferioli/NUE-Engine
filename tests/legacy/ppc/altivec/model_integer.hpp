// The instructions on integers and bits, as model.hpp says.
#pragma once
#include "altivec/model.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::ppc::test {

template <class T> void model_sum(Work& w, int sign, bool cut) {
    w.each<T>([&](int n) { const int64_t r = w.A<T>(n) + sign * w.B<T>(n); return cut ? w.cut<T>(r) : r; });
}
template <class T> void model_average(Work& w) { w.each<T>([&](int n) { return (w.A<T>(n) + w.B<T>(n) + 1) >> 1; }); }
template <class T> void model_extreme(Work& w, bool greater) {
    w.each<T>([&](int n) { return (w.A<T>(n) > w.B<T>(n)) == greater ? w.A<T>(n) : w.B<T>(n); });
}
template <class T> void model_compare(Work& w, bool equal) {
    w.each<T>([&](int n) { return (equal ? w.A<T>(n) == w.B<T>(n) : w.A<T>(n) > w.B<T>(n)) ? -1 : 0; });
    w.summary();
}
enum class Turn : uint8_t { Left, Right, Rotate };
template <class T> void model_shift(Work& w, Turn turn) {               // the sign of T says what comes in from the left
    constexpr int bits = 8 * sizeof(T);
    w.each<T>([&](int n) {
        const int by = int(w.B<T>(n) & (bits - 1));
        const int64_t v = w.A<T>(n);
        return turn == Turn::Left ? int64_t(uint64_t(v) << by) : turn == Turn::Right ? v >> by : int64_t(uint64_t(v) << by) | v >> (bits - by);
    });
}
// The product of the even or of the odd elements, twice as wide.
template <class From, class To> void model_product(Work& w, int odd) { w.each<To>([&](int n) { return w.A<From>(2 * n + odd) * w.B<From>(2 * n + odd); }); }
// Products within a word, and the word of C.
template <class X, class Y, class To> void model_products(Work& w, bool cut) {
    constexpr int per_word = 4 / sizeof(X);
    w.each<To>([&](int n) {
        int64_t sum = w.C<To>(n);
        for (int k = 0; k < per_word; ++k) sum += w.A<X>(per_word * n + k) * w.B<Y>(per_word * n + k);
        return cut ? w.cut<To>(sum) : sum;
    });
}
template <class X, class To> void model_across(Work& w) {
    constexpr int per_word = 4 / sizeof(X);
    w.each<To>([&](int n) {
        int64_t sum = w.B<To>(n);
        for (int k = 0; k < per_word; ++k) sum += w.A<X>(per_word * n + k);
        return w.cut<To>(sum);
    });
}

inline bool model_integer(Work& w, tool::Op op) {
    using tool::Op;
    using u8 = uint8_t; using s8 = int8_t; using u16 = uint16_t; using s16 = int16_t; using u32 = uint32_t; using s32 = int32_t;
    const auto bits = [&](auto f) { for (size_t k = 0; k < 16; ++k) w.d[k] = uint8_t(f(w.a[k], w.b[k], w.c[k])); };
    switch (op) {
        case Op::vand: bits([](int a, int b, int) { return a & b; }); return true;
        case Op::vandc: bits([](int a, int b, int) { return a & ~b; }); return true;
        case Op::vor: bits([](int a, int b, int) { return a | b; }); return true;
        case Op::vnor: bits([](int a, int b, int) { return ~(a | b); }); return true;
        case Op::vxor: bits([](int a, int b, int) { return a ^ b; }); return true;
        case Op::vsel: bits([](int a, int b, int c) { return (a & ~c) | (b & c); }); return true;

        case Op::vaddubm: model_sum<u8>(w, 1, false); return true;
        case Op::vadduhm: model_sum<u16>(w, 1, false); return true;
        case Op::vadduwm: model_sum<u32>(w, 1, false); return true;
        case Op::vaddubs: model_sum<u8>(w, 1, true); return true;
        case Op::vadduhs: model_sum<u16>(w, 1, true); return true;
        case Op::vadduws: model_sum<u32>(w, 1, true); return true;
        case Op::vaddsbs: model_sum<s8>(w, 1, true); return true;
        case Op::vaddshs: model_sum<s16>(w, 1, true); return true;
        case Op::vaddsws: model_sum<s32>(w, 1, true); return true;
        case Op::vsububm: model_sum<u8>(w, -1, false); return true;
        case Op::vsubuhm: model_sum<u16>(w, -1, false); return true;
        case Op::vsubuwm: model_sum<u32>(w, -1, false); return true;
        case Op::vsububs: model_sum<u8>(w, -1, true); return true;
        case Op::vsubuhs: model_sum<u16>(w, -1, true); return true;
        case Op::vsubuws: model_sum<u32>(w, -1, true); return true;
        case Op::vsubsbs: model_sum<s8>(w, -1, true); return true;
        case Op::vsubshs: model_sum<s16>(w, -1, true); return true;
        case Op::vsubsws: model_sum<s32>(w, -1, true); return true;
        case Op::vaddcuw: w.each<u32>([&](int n) { return (w.A<u32>(n) + w.B<u32>(n)) >> 32; }); return true;
        case Op::vsubcuw: w.each<u32>([&](int n) { return w.A<u32>(n) >= w.B<u32>(n) ? 1 : 0; }); return true;

        case Op::vavgub: model_average<u8>(w); return true;
        case Op::vavguh: model_average<u16>(w); return true;
        case Op::vavguw: model_average<u32>(w); return true;
        case Op::vavgsb: model_average<s8>(w); return true;
        case Op::vavgsh: model_average<s16>(w); return true;
        case Op::vavgsw: model_average<s32>(w); return true;
        case Op::vmaxub: model_extreme<u8>(w, true); return true;
        case Op::vmaxuh: model_extreme<u16>(w, true); return true;
        case Op::vmaxuw: model_extreme<u32>(w, true); return true;
        case Op::vmaxsb: model_extreme<s8>(w, true); return true;
        case Op::vmaxsh: model_extreme<s16>(w, true); return true;
        case Op::vmaxsw: model_extreme<s32>(w, true); return true;
        case Op::vminub: model_extreme<u8>(w, false); return true;
        case Op::vminuh: model_extreme<u16>(w, false); return true;
        case Op::vminuw: model_extreme<u32>(w, false); return true;
        case Op::vminsb: model_extreme<s8>(w, false); return true;
        case Op::vminsh: model_extreme<s16>(w, false); return true;
        case Op::vminsw: model_extreme<s32>(w, false); return true;

        case Op::vcmpequb: model_compare<u8>(w, true); return true;
        case Op::vcmpequh: model_compare<u16>(w, true); return true;
        case Op::vcmpequw: model_compare<u32>(w, true); return true;
        case Op::vcmpgtub: model_compare<u8>(w, false); return true;
        case Op::vcmpgtuh: model_compare<u16>(w, false); return true;
        case Op::vcmpgtuw: model_compare<u32>(w, false); return true;
        case Op::vcmpgtsb: model_compare<s8>(w, false); return true;
        case Op::vcmpgtsh: model_compare<s16>(w, false); return true;
        case Op::vcmpgtsw: model_compare<s32>(w, false); return true;

        case Op::vslb: model_shift<u8>(w, Turn::Left); return true;
        case Op::vslh: model_shift<u16>(w, Turn::Left); return true;
        case Op::vslw: model_shift<u32>(w, Turn::Left); return true;
        case Op::vsrb: model_shift<u8>(w, Turn::Right); return true;
        case Op::vsrh: model_shift<u16>(w, Turn::Right); return true;
        case Op::vsrw: model_shift<u32>(w, Turn::Right); return true;
        case Op::vsrab: model_shift<s8>(w, Turn::Right); return true;
        case Op::vsrah: model_shift<s16>(w, Turn::Right); return true;
        case Op::vsraw: model_shift<s32>(w, Turn::Right); return true;
        case Op::vrlb: model_shift<u8>(w, Turn::Rotate); return true;
        case Op::vrlh: model_shift<u16>(w, Turn::Rotate); return true;
        case Op::vrlw: model_shift<u32>(w, Turn::Rotate); return true;

        case Op::vmuleub: model_product<u8, u16>(w, 0); return true;
        case Op::vmuloub: model_product<u8, u16>(w, 1); return true;
        case Op::vmulesb: model_product<s8, s16>(w, 0); return true;
        case Op::vmulosb: model_product<s8, s16>(w, 1); return true;
        case Op::vmuleuh: model_product<u16, u32>(w, 0); return true;
        case Op::vmulouh: model_product<u16, u32>(w, 1); return true;
        case Op::vmulesh: model_product<s16, s32>(w, 0); return true;
        case Op::vmulosh: model_product<s16, s32>(w, 1); return true;
        case Op::vmhaddshs: w.each<s16>([&](int n) { return w.cut<s16>((w.A<s16>(n) * w.B<s16>(n) >> 15) + w.C<s16>(n)); }); return true;
        case Op::vmhraddshs: w.each<s16>([&](int n) { return w.cut<s16>(((w.A<s16>(n) * w.B<s16>(n) + 0x4000) >> 15) + w.C<s16>(n)); }); return true;
        case Op::vmladduhm: w.each<u16>([&](int n) { return w.A<u16>(n) * w.B<u16>(n) + w.C<u16>(n); }); return true;
        case Op::vmsumubm: model_products<u8, u8, u32>(w, false); return true;
        case Op::vmsummbm: model_products<s8, u8, s32>(w, false); return true;
        case Op::vmsumuhm: model_products<u16, u16, u32>(w, false); return true;
        case Op::vmsumuhs: model_products<u16, u16, u32>(w, true); return true;
        case Op::vmsumshm: model_products<s16, s16, s32>(w, false); return true;
        case Op::vmsumshs: model_products<s16, s16, s32>(w, true); return true;
        case Op::vsum4ubs: model_across<u8, u32>(w); return true;
        case Op::vsum4sbs: model_across<s8, s32>(w); return true;
        case Op::vsum4shs: model_across<s16, s32>(w); return true;
        case Op::vsum2sws: w.each<s32>([&](int n) { return n & 1 ? w.cut<s32>(w.A<s32>(n - 1) + w.A<s32>(n) + w.B<s32>(n)) : 0; }); return true;
        case Op::vsumsws: w.each<s32>([&](int n) { return n == 3 ? w.cut<s32>(w.A<s32>(0) + w.A<s32>(1) + w.A<s32>(2) + w.A<s32>(3) + w.B<s32>(3)) : 0; }); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::test
