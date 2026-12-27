// The instructions that move elements, as model.hpp says.
#pragma once
#include "altivec/model.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::ppc::test {

template <class T> void model_merge(Work& w, bool last) {
    const int from = last ? Work::count<T> / 2 : 0;
    w.each<T>([&](int n) { return n & 1 ? w.B<T>(from + n / 2) : w.A<T>(from + n / 2); });
}
template <class From, class To> void model_pack(Work& w, bool cut) {
    constexpr int half = Work::count<From>;
    w.each<To>([&](int n) { const int64_t v = n < half ? w.A<From>(n) : w.B<From>(n - half); return cut ? w.cut<To>(v) : v; });
}
template <class From, class To> void model_unpack(Work& w, bool last) {
    const int from = last ? Work::count<To> : 0;
    w.each<To>([&](int n) { return w.B<From>(from + n); });
}
inline int64_t model_pixel(int64_t word) {                              // bits 7, 8 to 12, 16 to 20 and 24 to 28, counted from the first
    const auto from = [&](int first, int size) { return word >> (32 - first - size) & ((1 << size) - 1); };
    return from(7, 1) << 15 | from(8, 5) << 10 | from(16, 5) << 5 | from(24, 5);
}
inline int64_t model_wide_pixel(int64_t half) { return (half >> 15 & 1) * 0xFF000000 | (half >> 10 & 31) << 16 | (half >> 5 & 31) << 8 | (half & 31); }

inline bool model_permute(Work& w, tool::Op op) {
    using tool::Op;
    using u8 = uint8_t; using s8 = int8_t; using u16 = uint16_t; using s16 = int16_t; using u32 = uint32_t; using s32 = int32_t;
    const auto both = [&](int n) { return n < 16 ? w.a[size_t(n)] : w.b[size_t(n - 16)]; };                  // the 32 bytes of A, B
    const auto of_a = [&](int n) { return n >= 0 && n < 16 ? w.a[size_t(n)] : 0; };                          // A with nothing on either side
    const int bits = w.b[15] & 7, bytes = w.b[15] >> 3 & 15;
    switch (op) {
        case Op::vmrghb: model_merge<u8>(w, false); return true;
        case Op::vmrghh: model_merge<u16>(w, false); return true;
        case Op::vmrghw: model_merge<u32>(w, false); return true;
        case Op::vmrglb: model_merge<u8>(w, true); return true;
        case Op::vmrglh: model_merge<u16>(w, true); return true;
        case Op::vmrglw: model_merge<u32>(w, true); return true;
        case Op::vspltb: w.each<u8>([&](int) { return w.B<u8>(w.number & 15); }); return true;
        case Op::vsplth: w.each<u16>([&](int) { return w.B<u16>(w.number & 7); }); return true;
        case Op::vspltw: w.each<u32>([&](int) { return w.B<u32>(w.number & 3); }); return true;
        case Op::vspltisb: w.each<s8>([&](int) { return w.number; }); return true;
        case Op::vspltish: w.each<s16>([&](int) { return w.number; }); return true;
        case Op::vspltisw: w.each<s32>([&](int) { return w.number; }); return true;

        case Op::vperm: w.each<u8>([&](int n) { return both(w.c[size_t(n)] & 31); }); return true;
        case Op::vsldoi: w.each<u8>([&](int n) { return both(w.number + n); }); return true;
        case Op::vsl: w.each<u8>([&](int n) { return of_a(n) << bits | of_a(n + 1) >> (8 - bits); }); return true;
        case Op::vsr: w.each<u8>([&](int n) { return of_a(n) >> bits | of_a(n - 1) << (8 - bits); }); return true;
        case Op::vslo: w.each<u8>([&](int n) { return of_a(n + bytes); }); return true;
        case Op::vsro: w.each<u8>([&](int n) { return of_a(n - bytes); }); return true;

        case Op::vpkuhum: model_pack<u16, u8>(w, false); return true;
        case Op::vpkuwum: model_pack<u32, u16>(w, false); return true;
        case Op::vpkuhus: model_pack<u16, u8>(w, true); return true;
        case Op::vpkuwus: model_pack<u32, u16>(w, true); return true;
        case Op::vpkshus: model_pack<s16, u8>(w, true); return true;
        case Op::vpkswus: model_pack<s32, u16>(w, true); return true;
        case Op::vpkshss: model_pack<s16, s8>(w, true); return true;
        case Op::vpkswss: model_pack<s32, s16>(w, true); return true;
        case Op::vpkpx: w.each<u16>([&](int n) { return model_pixel(n < 4 ? w.A<u32>(n) : w.B<u32>(n - 4)); }); return true;
        case Op::vupkhsb: model_unpack<s8, s16>(w, false); return true;
        case Op::vupklsb: model_unpack<s8, s16>(w, true); return true;
        case Op::vupkhsh: model_unpack<s16, s32>(w, false); return true;
        case Op::vupklsh: model_unpack<s16, s32>(w, true); return true;
        case Op::vupkhpx: w.each<u32>([&](int n) { return model_wide_pixel(w.B<u16>(n)); }); return true;
        case Op::vupklpx: w.each<u32>([&](int n) { return model_wide_pixel(w.B<u16>(n + 4)); }); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::test
