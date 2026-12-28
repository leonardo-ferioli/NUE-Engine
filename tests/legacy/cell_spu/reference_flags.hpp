// What single precision leaves in FPSCR, as the document puts it: 9.1 for the conditions, table 9-2 for who can have them, 9.3 for the places. reference.hpp includes this.
// The functions have the names of isa::Op and take FPSCR behind their operands.
#pragma once
#include "reference_float.hpp"

#include <initializer_list>

namespace nue::legacy::cell_spu::reference {

enum : u32 { kDiffers = 1, kUnderflow = 2, kOverflow = 4 };             // bits 31, 30, 29 of the word

// `before` is the result before rounding, with every digit it has.
inline u32 happened(const Signed<Single>& before, std::initializer_list<u32> operands) {
    static const Single least = Single::of(1, -126), most = Single::of(0xFFFFFF, 105), ieee_ends = Single::of(1, 128);
    u32 flags = 0;
    for (const u32 x : operands) {
        const u32 exponent = x >> 23 & 0xFF, fraction = x & 0x7FFFFF;
        if (exponent == 255 || (exponent == 0 && fraction != 0)) flags |= kDiffers;
    }
    if (before.size.top() < 0) return flags;                            // 0
    if (before.size.compare(least) < 0) flags |= kUnderflow | kDiffers;
    if (before.size.compare(most) > 0) flags |= kOverflow;
    if (before.size.compare(ieee_ends) >= 0) flags |= kDiffers;         // the result has the largest exponent
    return flags;
}
// The slice of a word has its flags in the word of FPSCR with the same number.
template <class F> void note(Quad& fpscr, F flags) { for (int n = 0; n < 4; ++n) set<u32>(fpscr, n, get<u32>(fpscr, n) | flags(n)); }

inline Quad fa(const Quad& a, const Quad& b, Quad& f) {
    note(f, [&](int n) { const u32 x = get<u32>(a, n), y = get<u32>(b, n); return happened(sum(single(x), single(y)), {x, y}); });
    return fa(a, b);
}
inline Quad fs(const Quad& a, const Quad& b, Quad& f) {
    note(f, [&](int n) { const u32 x = get<u32>(a, n), y = get<u32>(b, n); return happened(sum(single(x), negative(single(y))), {x, y}); });
    return fs(a, b);
}
inline Quad fm(const Quad& a, const Quad& b, Quad& f) {
    note(f, [&](int n) { const u32 x = get<u32>(a, n), y = get<u32>(b, n); return happened(product(x, y), {x, y}); });
    return fm(a, b);
}
inline Quad fma(const Quad& a, const Quad& b, const Quad& c, Quad& f) {
    note(f, [&](int n) { const u32 x = get<u32>(a, n), y = get<u32>(b, n), z = get<u32>(c, n); return happened(sum(product(x, y), single(z)), {x, y, z}); });
    return fma(a, b, c);
}
inline Quad fms(const Quad& a, const Quad& b, const Quad& c, Quad& f) {
    note(f, [&](int n) { const u32 x = get<u32>(a, n), y = get<u32>(b, n), z = get<u32>(c, n); return happened(sum(product(x, y), negative(single(z))), {x, y, z}); });
    return fms(a, b, c);
}
inline Quad fnms(const Quad& a, const Quad& b, const Quad& c, Quad& f) {
    note(f, [&](int n) { const u32 x = get<u32>(a, n), y = get<u32>(b, n), z = get<u32>(c, n); return happened(sum(single(z), negative(product(x, y))), {x, y, z}); });
    return fnms(a, b, c);
}
inline Quad fi(const Quad& a, const Quad& b, Quad& f) {
    note(f, [&](int n) {
        const u32 x = get<u32>(a, n), estimate = get<u32>(b, n), exponent = estimate >> 23 & 0xFF;
        const u64 point = 0x2000 | (estimate >> 10 & 0x1FFF), step = estimate & 0x3FF, y = x & 0x7FFFF;
        return happened({estimate >> 31 != 0, exponent ? Single::of((point << 19) - step * y, int(exponent) - 127 - 32) : Single{}}, {x, estimate});
    });
    return fi(a, b);
}
inline Quad csflt(const Quad& a, s32 i8, Quad& f) {                     // an integer has no exponent that IEEE would mind
    note(f, [&](int n) { const s64 v = get<s32>(a, n); return happened({v < 0, Single::of(u64(v < 0 ? -v : v), i8 - 155)}, {}); });
    return csflt(a, i8);
}
inline Quad cuflt(const Quad& a, s32 i8, Quad& f) {
    note(f, [&](int n) { return happened({false, Single::of(get<u32>(a, n), i8 - 155)}, {}); });
    return cuflt(a, i8);
}
// Division by zero of slice n is bit 116 + n of the register, whose last word begins with bit 96.
inline void note_zeros(const Quad& a, Quad& f) {
    for (int n = 0; n < 4; ++n) if ((get<u32>(a, n) >> 23 & 0xFF) == 0) set<u32>(f, 3, get<u32>(f, 3) | 1u << (31 - (116 + n - 96)));
}
inline Quad frest(const Quad& a, Quad& f) { note_zeros(a, f); return frest(a); }
inline Quad frsqest(const Quad& a, Quad& f) { note_zeros(a, f); return frsqest(a); }

}  // namespace nue::legacy::cell_spu::reference
