// The Emotion Engine's parallel operations on 128 bits, lane by lane. Called by generated code and by the interpreter.
//
// Every function has the name of its instruction. `a` is the register that the instruction calls rs and `b` the one it calls rt; shifts have the value first (it is rt there) and the amount after it. Results are
// returned, never written in place: rd may be one of the operands, and rd = 0 is the caller's business. Instructions that write HI and LO take both 128-bit registers of the context first.
// Lane 0 is the least significant one, as in Reg128.
//
// Plain loops over arrays, no intrinsics: compilers make vectors of them on every host. The results are those that a console gave (ps2autotests, tests/cpu/ee_simd/*.expected).
#pragma once

#include "nue_legacy/mips/ops/integer.hpp"

#include <cstring>
#include <limits>
#include <type_traits>

namespace nue::legacy::mips::ops::mmi {

namespace detail {
template <class T> inline constexpr unsigned kLanes = 16 / sizeof(T);

// The lanes of a register as numbers of one type. Copies: a register is written with one lane size and read with another all the time, and this is the way that every compiler agrees about.
template <class T> struct Lanes {
    T at[kLanes<T>];
    Lanes() = default;
    explicit Lanes(const Reg128& r) { std::memcpy(at, &r, 16); }
    Reg128 whole() const { Reg128 r; std::memcpy(&r, at, 16); return r; }
};
// f(a, b) for each pair of lanes
template <class T, class F> inline Reg128 each(const Reg128& a, const Reg128& b, F f) {
    const Lanes<T> x(a), y(b);
    Lanes<T> z;
    for (unsigned i = 0; i < kLanes<T>; ++i) z.at[i] = T(f(x.at[i], y.at[i]));
    return z.whole();
}
template <class T, class F> inline Reg128 each(const Reg128& a, F f) {
    const Lanes<T> x(a);
    Lanes<T> z;
    for (unsigned i = 0; i < kLanes<T>; ++i) z.at[i] = T(f(x.at[i]));
    return z.whole();
}

// A type in which two lanes can be added and subtracted without losing anything, and the way back to the nearest number that a lane holds
template <class T> using Wide = std::conditional_t<sizeof(T) == 4, int64_t, int32_t>;
template <class T> inline T saturated(Wide<T> v) {
    constexpr Wide<T> low = (std::numeric_limits<T>::min)(), high = (std::numeric_limits<T>::max)();
    return T(v < low ? low : v > high ? high : v);
}
template <class T> inline Reg128 add_saturated(const Reg128& a, const Reg128& b) { return each<T>(a, b, [](T x, T y) { return saturated<T>(Wide<T>(x) + Wide<T>(y)); }); }
template <class T> inline Reg128 sub_saturated(const Reg128& a, const Reg128& b) { return each<T>(a, b, [](T x, T y) { return saturated<T>(Wide<T>(x) - Wide<T>(y)); }); }

// The lanes of the lower or the upper halves of both, in turn: b's first, then a's
template <class T, bool Upper> inline Reg128 interleave(const Reg128& a, const Reg128& b) {
    constexpr unsigned half = kLanes<T> / 2, from = Upper ? half : 0;
    const Lanes<T> x(a), y(b);
    Lanes<T> z;
    for (unsigned i = 0; i < half; ++i) { z.at[2 * i] = y.at[from + i]; z.at[2 * i + 1] = x.at[from + i]; }
    return z.whole();
}
// The even lanes of both: b's in the lower half, a's in the upper one
template <class T> inline Reg128 pack(const Reg128& a, const Reg128& b) {
    constexpr unsigned half = kLanes<T> / 2;
    const Lanes<T> x(a), y(b);
    Lanes<T> z;
    for (unsigned i = 0; i < half; ++i) { z.at[i] = y.at[2 * i]; z.at[half + i] = x.at[2 * i]; }
    return z.whole();
}
// Lane i of the result is lane from[i]
template <class T, unsigned... From> inline Reg128 arrange(const Reg128& a) {
    static_assert(sizeof...(From) == kLanes<T>);
    const Lanes<T> x(a);
    const Lanes<T> z = [&] { Lanes<T> w; unsigned i = 0; ((w.at[i++] = x.at[From]), ...); return w; }();
    return z.whole();
}
inline uint64_t extended(uint32_t v) { return uint64_t(int64_t(int32_t(v))); }
}  // namespace detail

// ---- add and subtract: b 8 bits, h 16, w 32. Without a letter the result wraps, `s` keeps it inside the signed numbers, `u` inside the unsigned ones
inline Reg128 paddb(const Reg128& a, const Reg128& b) { return detail::each<uint8_t>(a, b, [](uint8_t x, uint8_t y) { return x + y; }); }
inline Reg128 paddh(const Reg128& a, const Reg128& b) { return detail::each<uint16_t>(a, b, [](uint16_t x, uint16_t y) { return x + y; }); }
inline Reg128 paddw(const Reg128& a, const Reg128& b) { return detail::each<uint32_t>(a, b, [](uint32_t x, uint32_t y) { return x + y; }); }
inline Reg128 psubb(const Reg128& a, const Reg128& b) { return detail::each<uint8_t>(a, b, [](uint8_t x, uint8_t y) { return x - y; }); }
inline Reg128 psubh(const Reg128& a, const Reg128& b) { return detail::each<uint16_t>(a, b, [](uint16_t x, uint16_t y) { return x - y; }); }
inline Reg128 psubw(const Reg128& a, const Reg128& b) { return detail::each<uint32_t>(a, b, [](uint32_t x, uint32_t y) { return x - y; }); }
inline Reg128 paddsb(const Reg128& a, const Reg128& b) { return detail::add_saturated<int8_t>(a, b); }
inline Reg128 paddsh(const Reg128& a, const Reg128& b) { return detail::add_saturated<int16_t>(a, b); }
inline Reg128 paddsw(const Reg128& a, const Reg128& b) { return detail::add_saturated<int32_t>(a, b); }
inline Reg128 psubsb(const Reg128& a, const Reg128& b) { return detail::sub_saturated<int8_t>(a, b); }
inline Reg128 psubsh(const Reg128& a, const Reg128& b) { return detail::sub_saturated<int16_t>(a, b); }
inline Reg128 psubsw(const Reg128& a, const Reg128& b) { return detail::sub_saturated<int32_t>(a, b); }
inline Reg128 paddub(const Reg128& a, const Reg128& b) { return detail::add_saturated<uint8_t>(a, b); }
inline Reg128 padduh(const Reg128& a, const Reg128& b) { return detail::add_saturated<uint16_t>(a, b); }
inline Reg128 padduw(const Reg128& a, const Reg128& b) { return detail::add_saturated<uint32_t>(a, b); }
inline Reg128 psubub(const Reg128& a, const Reg128& b) { return detail::sub_saturated<uint8_t>(a, b); }
inline Reg128 psubuh(const Reg128& a, const Reg128& b) { return detail::sub_saturated<uint16_t>(a, b); }
inline Reg128 psubuw(const Reg128& a, const Reg128& b) { return detail::sub_saturated<uint32_t>(a, b); }
// The four halfwords below are subtracted, the four above added
inline Reg128 padsbh(const Reg128& a, const Reg128& b) {
    const detail::Lanes<uint16_t> x(a), y(b);
    detail::Lanes<uint16_t> z;
    for (unsigned i = 0; i < 4; ++i) z.at[i] = uint16_t(x.at[i] - y.at[i]);
    for (unsigned i = 4; i < 8; ++i) z.at[i] = uint16_t(x.at[i] + y.at[i]);
    return z.whole();
}

// ---- comparisons (all ones where it holds), the greater, the smaller, the size. The most negative number has no positive one: its size is the most positive
inline Reg128 pcgtb(const Reg128& a, const Reg128& b) { return detail::each<int8_t>(a, b, [](int8_t x, int8_t y) { return x > y ? -1 : 0; }); }
inline Reg128 pcgth(const Reg128& a, const Reg128& b) { return detail::each<int16_t>(a, b, [](int16_t x, int16_t y) { return x > y ? -1 : 0; }); }
inline Reg128 pcgtw(const Reg128& a, const Reg128& b) { return detail::each<int32_t>(a, b, [](int32_t x, int32_t y) { return x > y ? -1 : 0; }); }
inline Reg128 pceqb(const Reg128& a, const Reg128& b) { return detail::each<int8_t>(a, b, [](int8_t x, int8_t y) { return x == y ? -1 : 0; }); }
inline Reg128 pceqh(const Reg128& a, const Reg128& b) { return detail::each<int16_t>(a, b, [](int16_t x, int16_t y) { return x == y ? -1 : 0; }); }
inline Reg128 pceqw(const Reg128& a, const Reg128& b) { return detail::each<int32_t>(a, b, [](int32_t x, int32_t y) { return x == y ? -1 : 0; }); }
inline Reg128 pmaxh(const Reg128& a, const Reg128& b) { return detail::each<int16_t>(a, b, [](int16_t x, int16_t y) { return x > y ? x : y; }); }
inline Reg128 pmaxw(const Reg128& a, const Reg128& b) { return detail::each<int32_t>(a, b, [](int32_t x, int32_t y) { return x > y ? x : y; }); }
inline Reg128 pminh(const Reg128& a, const Reg128& b) { return detail::each<int16_t>(a, b, [](int16_t x, int16_t y) { return x < y ? x : y; }); }
inline Reg128 pminw(const Reg128& a, const Reg128& b) { return detail::each<int32_t>(a, b, [](int32_t x, int32_t y) { return x < y ? x : y; }); }
inline Reg128 pabsh(const Reg128& b) { return detail::each<int16_t>(b, [](int16_t y) { return detail::saturated<int16_t>(y < 0 ? -int32_t(y) : int32_t(y)); }); }
inline Reg128 pabsw(const Reg128& b) { return detail::each<int32_t>(b, [](int32_t y) { return detail::saturated<int32_t>(y < 0 ? -int64_t(y) : int64_t(y)); }); }

// ---- all 128 bits
inline Reg128 pand(const Reg128& a, const Reg128& b) { return detail::each<uint64_t>(a, b, [](uint64_t x, uint64_t y) { return x & y; }); }
inline Reg128 por(const Reg128& a, const Reg128& b) { return detail::each<uint64_t>(a, b, [](uint64_t x, uint64_t y) { return x | y; }); }
inline Reg128 pxor(const Reg128& a, const Reg128& b) { return detail::each<uint64_t>(a, b, [](uint64_t x, uint64_t y) { return x ^ y; }); }
inline Reg128 pnor(const Reg128& a, const Reg128& b) { return detail::each<uint64_t>(a, b, [](uint64_t x, uint64_t y) { return ~(x | y); }); }

// ---- shifts. The amount in the instruction has five bits; a halfword uses four of them
inline Reg128 psllh(const Reg128& v, unsigned amount) { return detail::each<uint16_t>(v, [n = amount & 15](uint16_t x) { return uint32_t(x) << n; }); }
inline Reg128 psrlh(const Reg128& v, unsigned amount) { return detail::each<uint16_t>(v, [n = amount & 15](uint16_t x) { return uint32_t(x) >> n; }); }
inline Reg128 psrah(const Reg128& v, unsigned amount) { return detail::each<int16_t>(v, [n = amount & 15](int16_t x) { return int32_t(x) >> n; }); }
inline Reg128 psllw(const Reg128& v, unsigned amount) { return detail::each<uint32_t>(v, [n = amount & 31](uint32_t x) { return x << n; }); }
inline Reg128 psrlw(const Reg128& v, unsigned amount) { return detail::each<uint32_t>(v, [n = amount & 31](uint32_t x) { return x >> n; }); }
inline Reg128 psraw(const Reg128& v, unsigned amount) { return detail::each<int32_t>(v, [n = amount & 31](int32_t x) { return x >> n; }); }
// By the amount in the same lane of another register: the low word of each half, and the result sign extended over that half (psrlvw too)
inline Reg128 psllvw(const Reg128& v, const Reg128& amount) { return detail::each<uint64_t>(v, amount, [](uint64_t x, uint64_t n) { return detail::extended(uint32_t(x) << (n & 31)); }); }
inline Reg128 psrlvw(const Reg128& v, const Reg128& amount) { return detail::each<uint64_t>(v, amount, [](uint64_t x, uint64_t n) { return detail::extended(uint32_t(x) >> (n & 31)); }); }
inline Reg128 psravw(const Reg128& v, const Reg128& amount) { return detail::each<uint64_t>(v, amount, [](uint64_t x, uint64_t n) { return uint64_t(int64_t(int32_t(uint32_t(x)) >> (n & 31))); }); }
// a and b side by side, a above, moved down by `sa` bytes (ctx.sa); the lower 128 bits of that
inline Reg128 qfsrv(const Reg128& a, const Reg128& b, uint32_t sa) {
    uint8_t both[32];
    std::memcpy(both, &b, 16);
    std::memcpy(both + 16, &a, 16);
    Reg128 r;
    std::memcpy(&r, both + (sa & 15), 16);
    return r;
}

// ---- lanes to other places
inline Reg128 pextlb(const Reg128& a, const Reg128& b) { return detail::interleave<uint8_t, false>(a, b); }
inline Reg128 pextlh(const Reg128& a, const Reg128& b) { return detail::interleave<uint16_t, false>(a, b); }
inline Reg128 pextlw(const Reg128& a, const Reg128& b) { return detail::interleave<uint32_t, false>(a, b); }
inline Reg128 pextub(const Reg128& a, const Reg128& b) { return detail::interleave<uint8_t, true>(a, b); }
inline Reg128 pextuh(const Reg128& a, const Reg128& b) { return detail::interleave<uint16_t, true>(a, b); }
inline Reg128 pextuw(const Reg128& a, const Reg128& b) { return detail::interleave<uint32_t, true>(a, b); }
inline Reg128 ppacb(const Reg128& a, const Reg128& b) { return detail::pack<uint8_t>(a, b); }
inline Reg128 ppach(const Reg128& a, const Reg128& b) { return detail::pack<uint16_t>(a, b); }
inline Reg128 ppacw(const Reg128& a, const Reg128& b) { return detail::pack<uint32_t>(a, b); }
inline Reg128 pcpyld(const Reg128& a, const Reg128& b) { return detail::interleave<uint64_t, false>(a, b); }
// The other way round than pcpyld: a's upper half goes below, b's above
inline Reg128 pcpyud(const Reg128& a, const Reg128& b) { return detail::interleave<uint64_t, true>(b, a); }
// pinth: the four halfwords of a's upper half between those of b's lower one. pinteh: the even halfwords of both
inline Reg128 pinth(const Reg128& a, const Reg128& b) {
    const detail::Lanes<uint16_t> x(a), y(b);
    detail::Lanes<uint16_t> z;
    for (unsigned i = 0; i < 4; ++i) { z.at[2 * i] = y.at[i]; z.at[2 * i + 1] = x.at[4 + i]; }
    return z.whole();
}
inline Reg128 pinteh(const Reg128& a, const Reg128& b) { return detail::each<uint32_t>(a, b, [](uint32_t x, uint32_t y) { return x << 16 | (y & 0xFFFF); }); }
inline Reg128 pcpyh(const Reg128& b) { return detail::arrange<uint16_t, 0, 0, 0, 0, 4, 4, 4, 4>(b); }
inline Reg128 pexeh(const Reg128& b) { return detail::arrange<uint16_t, 2, 1, 0, 3, 6, 5, 4, 7>(b); }
inline Reg128 pexch(const Reg128& b) { return detail::arrange<uint16_t, 0, 2, 1, 3, 4, 6, 5, 7>(b); }
inline Reg128 prevh(const Reg128& b) { return detail::arrange<uint16_t, 3, 2, 1, 0, 7, 6, 5, 4>(b); }
inline Reg128 pexew(const Reg128& b) { return detail::arrange<uint32_t, 2, 1, 0, 3>(b); }
inline Reg128 pexcw(const Reg128& b) { return detail::arrange<uint32_t, 0, 2, 1, 3>(b); }
inline Reg128 prot3w(const Reg128& b) { return detail::arrange<uint32_t, 1, 2, 0, 3>(b); }

// ---- colours, one in each word: 1-5-5-5 bits to 8-8-8-8 (the low bits of each part are 0) and back
inline Reg128 pext5(const Reg128& b) {
    return detail::each<uint32_t>(b, [](uint32_t v) { return (v & 0x1F) << 3 | (v & 0x3E0) << 6 | (v & 0x7C00) << 9 | (v & 0x8000) << 16; });
}
inline Reg128 ppac5(const Reg128& b) {
    return detail::each<uint32_t>(b, [](uint32_t v) { return (v >> 3 & 0x1F) | (v >> 6 & 0x3E0) | (v >> 9 & 0x7C00) | (v >> 16 & 0x8000); });
}

// ---- words 0 and 2 multiplied. Each half has a 64-bit result, which goes to rd whole and to LO and HI as two words that are sign extended; pmadd and pmsub start from what the two words were
namespace detail {
template <bool Signed, class F> inline Reg128 multiply_words(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b, F f) {
    Reg128 r;
    for (unsigned i = 0; i < 2; ++i) {
        const uint32_t x = a.u32[2 * i], y = b.u32[2 * i];
        const uint64_t product = Signed ? uint64_t(int64_t(int32_t(x)) * int64_t(int32_t(y))) : uint64_t(x) * y;
        const uint64_t v = f(uint64_t(hi.u32[2 * i]) << 32 | lo.u32[2 * i], product);
        lo.u64[i] = extended(uint32_t(v));
        hi.u64[i] = extended(uint32_t(v >> 32));
        r.u64[i] = v;
    }
    return r;
}
}  // namespace detail
inline Reg128 pmultw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) { return detail::multiply_words<true>(hi, lo, a, b, [](uint64_t, uint64_t p) { return p; }); }
inline Reg128 pmultuw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) { return detail::multiply_words<false>(hi, lo, a, b, [](uint64_t, uint64_t p) { return p; }); }
inline Reg128 pmaddw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) { return detail::multiply_words<true>(hi, lo, a, b, [](uint64_t v, uint64_t p) { return v + p; }); }
inline Reg128 pmadduw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) { return detail::multiply_words<false>(hi, lo, a, b, [](uint64_t v, uint64_t p) { return v + p; }); }
inline Reg128 pmsubw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) { return detail::multiply_words<true>(hi, lo, a, b, [](uint64_t v, uint64_t p) { return v - p; }); }

// ---- eight halfwords multiplied, or multiplied and joined in pairs. The eight words, 0 to 7, live in LO.0 LO.1 HI.0 HI.1 LO.2 LO.3 HI.2 HI.3; rd gets the even ones
namespace detail {
struct EightWords {
    uint32_t at[8];
    EightWords() = default;
    EightWords(const Reg128& hi, const Reg128& lo) : at{lo.u32[0], lo.u32[1], hi.u32[0], hi.u32[1], lo.u32[2], lo.u32[3], hi.u32[2], hi.u32[3]} {}
    Reg128 store(Reg128& hi, Reg128& lo) const {
        const Reg128 h = {.u32 = {at[2], at[3], at[6], at[7]}}, l = {.u32 = {at[0], at[1], at[4], at[5]}};
        hi = h;
        lo = l;
        return {.u32 = {at[0], at[2], at[4], at[6]}};
    }
};
inline EightWords products(const Reg128& a, const Reg128& b) {
    const Lanes<int16_t> x(a), y(b);
    EightWords p;
    for (unsigned i = 0; i < 8; ++i) p.at[i] = uint32_t(int32_t(x.at[i]) * int32_t(y.at[i]));
    return p;
}
}  // namespace detail
inline Reg128 pmulth(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) { return detail::products(a, b).store(hi, lo); }
inline Reg128 pmaddh(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) {
    detail::EightWords v(hi, lo);
    const detail::EightWords p = detail::products(a, b);
    for (unsigned i = 0; i < 8; ++i) v.at[i] += p.at[i];
    return v.store(hi, lo);
}
inline Reg128 pmsubh(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) {
    detail::EightWords v(hi, lo);
    const detail::EightWords p = detail::products(a, b);
    for (unsigned i = 0; i < 8; ++i) v.at[i] -= p.at[i];
    return v.store(hi, lo);
}
// The product of the odd halfword plus, or minus, that of the even one below it, in the even words. The manual leaves the odd words open; the console has the odd product there, and phmsbh its complement
inline Reg128 phmadh(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) {
    detail::EightWords v = detail::products(a, b);
    for (unsigned i = 0; i < 8; i += 2) v.at[i] = v.at[i + 1] + v.at[i];
    return v.store(hi, lo);
}
inline Reg128 phmsbh(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) {
    detail::EightWords v = detail::products(a, b);
    for (unsigned i = 0; i < 8; i += 2) { v.at[i] = v.at[i + 1] - v.at[i]; v.at[i + 1] = ~v.at[i + 1]; }
    return v.store(hi, lo);
}

// ---- division: quotients to LO, remainders to HI, nothing to rd. A zero divisor and 0x80000000 / -1 have the results of div and divu (ops/integer.hpp)
inline void pdivw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) {
    for (unsigned i = 0; i < 2; ++i) {
        Reg64 h = {}, l = {};
        integer::div(h, l, a.u32[2 * i], b.u32[2 * i]);
        hi.u64[i] = h.u64;
        lo.u64[i] = l.u64;
    }
}
inline void pdivuw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) {
    for (unsigned i = 0; i < 2; ++i) {
        Reg64 h = {}, l = {};
        integer::divu(h, l, a.u32[2 * i], b.u32[2 * i]);
        hi.u64[i] = h.u64;
        lo.u64[i] = l.u64;
    }
}
// Four words by one halfword, the lowest of b, as a signed number
inline void pdivbw(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b) {
    const uint32_t divisor = uint32_t(int32_t(b.s16[0]));
    for (unsigned i = 0; i < 4; ++i) {
        Reg32 h = {}, l = {};
        integer::div(h, l, a.u32[i], divisor);
        hi.u32[i] = h.u32;
        lo.u32[i] = l.u32;
    }
}

// ---- HI and LO to a register and back. pmfhi, pmflo, pmthi and pmtlo copy 128 bits and need no function
inline Reg128 pmfhl_lw(const Reg128& hi, const Reg128& lo) { return {.u32 = {lo.u32[0], hi.u32[0], lo.u32[2], hi.u32[2]}}; }
inline Reg128 pmfhl_uw(const Reg128& hi, const Reg128& lo) { return {.u32 = {lo.u32[1], hi.u32[1], lo.u32[3], hi.u32[3]}}; }
// The low words of HI and LO as one number of 64 bits, kept inside 32 and sign extended again
inline Reg128 pmfhl_slw(const Reg128& hi, const Reg128& lo) {
    Reg128 r;
    for (unsigned i = 0; i < 2; ++i) {
        const int64_t v = int64_t(uint64_t(hi.u32[2 * i]) << 32 | lo.u32[2 * i]);
        r.s64[i] = v < INT32_MIN ? int64_t(INT32_MIN) : v > INT32_MAX ? int64_t(INT32_MAX) : v;
    }
    return r;
}
// Each of the eight words as a halfword: its lower half, or the nearest number that fits
inline Reg128 pmfhl_lh(const Reg128& hi, const Reg128& lo) {
    const detail::EightWords v(hi, lo);
    detail::Lanes<uint16_t> z;
    for (unsigned i = 0; i < 8; ++i) z.at[i] = uint16_t(v.at[i]);
    return z.whole();
}
inline Reg128 pmfhl_sh(const Reg128& hi, const Reg128& lo) {
    const detail::EightWords v(hi, lo);
    detail::Lanes<int16_t> z;
    for (unsigned i = 0; i < 8; ++i) z.at[i] = detail::saturated<int16_t>(int32_t(v.at[i]));
    return z.whole();
}
// The upper words of each half of HI and LO stay
inline void pmthl_lw(Reg128& hi, Reg128& lo, const Reg128& a) {
    lo.u32[0] = a.u32[0];
    hi.u32[0] = a.u32[1];
    lo.u32[2] = a.u32[2];
    hi.u32[2] = a.u32[3];
}

}  // namespace nue::legacy::mips::ops::mmi
