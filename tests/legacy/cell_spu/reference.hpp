// What each instruction of the SPU does, element by element in the guest's order, written from the Synergistic Processor Unit Instruction Set Architecture 1.2 and apart from
// ops.h: bytes in an array, no vectors, no lanes, no floating point of the host. Slow, and meant to be read next to the document. The functions have the names of isa::Op.
//
// A floating-point number is put into one wide whole number, wide enough for every exponent there is. So a sum or a product is exact, and cutting or rounding it is looking at bits.
#pragma once
#include "nue_legacy/cell_spu/ops.h"

#include <cstdint>
#include <cstring>

namespace nue::legacy::cell_spu::reference {

using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
using s8 = int8_t; using s16 = int16_t; using s32 = int32_t; using s64 = int64_t;

// ---- a register: byte 0 is the guest's first
struct Quad {
    u8 b[16] = {};
    bool operator==(const Quad&) const = default;
};
inline Quad quad(const SPURegister& r) { Quad q; for (int n = 0; n < 16; ++n) q.b[n] = r.u8[15 - n]; return q; }
inline SPURegister reg(const Quad& q) { SPURegister r; for (int n = 0; n < 16; ++n) r.u8[15 - n] = q.b[n]; return r; }

template <class T> T get(const Quad& q, int n) {
    u64 v = 0;
    for (size_t k = 0; k < sizeof(T); ++k) v = v << 8 | q.b[size_t(n) * sizeof(T) + k];
    return T(v);
}
template <class T> void set(Quad& q, int n, T value) {
    u64 v = u64(value);
    for (size_t k = sizeof(T); k--; v >>= 8) q.b[size_t(n) * sizeof(T) + k] = u8(v);
}
template <class T, class F> Quad each(F f) { Quad r; for (int n = 0; n < int(16 / sizeof(T)); ++n) set<T>(r, n, T(f(n))); return r; }
template <class T, class F> Quad with(const Quad& a, F f) { return each<T>([&](int n) { return f(get<T>(a, n)); }); }
template <class T, class F> Quad with(const Quad& a, const Quad& b, F f) { return each<T>([&](int n) { return f(get<T>(a, n), get<T>(b, n)); }); }
template <class T, class F> Quad with(const Quad& a, const Quad& b, const Quad& c, F f) { return each<T>([&](int n) { return f(get<T>(a, n), get<T>(b, n), get<T>(c, n)); }); }
inline Quad first(u32 v) { Quad r; set<u32>(r, 0, v); return r; }

// ---- constants
inline Quad ilh(u32 i) { return each<u16>([&](int) { return i; }); }
inline Quad ilhu(u32 i) { return each<u32>([&](int) { return i << 16; }); }
inline Quad il(s32 i) { return each<u32>([&](int) { return s32(s16(i)); }); }
inline Quad ila(u32 i) { return each<u32>([&](int) { return i & 0x3FFFF; }); }
inline Quad iohl(const Quad& t, u32 i) { return with<u32>(t, [&](u32 x) { return x | (i & 0xFFFF); }); }
inline Quad fsmbi(u32 i) { return each<u8>([&](int n) { return i >> (15 - n) & 1 ? 0xFF : 0; }); }

// ---- integers
inline Quad ah(const Quad& a, const Quad& b) { return with<u16>(a, b, [](u32 x, u32 y) { return x + y; }); }
inline Quad ahi(const Quad& a, s32 i) { return with<u16>(a, [&](u32 x) { return x + u32(i); }); }
inline Quad a(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 y) { return x + y; }); }
inline Quad ai(const Quad& a, s32 i) { return with<u32>(a, [&](u32 x) { return x + u32(i); }); }
inline Quad sfh(const Quad& a, const Quad& b) { return with<u16>(a, b, [](u32 x, u32 y) { return y - x; }); }
inline Quad sfhi(const Quad& a, s32 i) { return with<u16>(a, [&](u32 x) { return u32(i) - x; }); }
inline Quad sf(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 y) { return y - x; }); }
inline Quad sfi(const Quad& a, s32 i) { return with<u32>(a, [&](u32 x) { return u32(i) - x; }); }
inline Quad addx(const Quad& a, const Quad& b, const Quad& t) { return with<u32>(a, b, t, [](u32 x, u32 y, u32 c) { return x + y + (c & 1); }); }
inline Quad cg(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u64 x, u64 y) { return (x + y) >> 32; }); }
inline Quad cgx(const Quad& a, const Quad& b, const Quad& t) { return with<u32>(a, b, t, [](u64 x, u64 y, u64 c) { return (x + y + (c & 1)) >> 32; }); }
inline Quad sfx(const Quad& a, const Quad& b, const Quad& t) { return with<u32>(a, b, t, [](u32 x, u32 y, u32 c) { return y + ~x + (c & 1); }); }
inline Quad bg(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 y) { return (u64(y) + u64(u32(~x)) + 1) >> 32; }); }
inline Quad bgx(const Quad& a, const Quad& b, const Quad& t) { return with<u32>(a, b, t, [](u32 x, u32 y, u32 c) { return (u64(y) + u64(u32(~x)) + (c & 1)) >> 32; }); }
// The halves of a word are halfwords 2n and 2n + 1.
template <class H, class F> Quad halves(const Quad& a, const Quad& b, int which_a, int which_b, F f) {
    return each<u32>([&](int n) { return f(s64(get<H>(a, 2 * n + which_a)), s64(get<H>(b, 2 * n + which_b)), n); });
}
inline Quad mpy(const Quad& a, const Quad& b) { return halves<s16>(a, b, 1, 1, [](s64 x, s64 y, int) { return x * y; }); }
inline Quad mpyu(const Quad& a, const Quad& b) { return halves<u16>(a, b, 1, 1, [](s64 x, s64 y, int) { return x * y; }); }
inline Quad mpyi(const Quad& a, s32 i) { return halves<s16>(a, a, 1, 1, [&](s64 x, s64, int) { return x * i; }); }
inline Quad mpyui(const Quad& a, s32 i) { return halves<u16>(a, a, 1, 1, [&](s64 x, s64, int) { return x * u16(i); }); }
inline Quad mpya(const Quad& a, const Quad& b, const Quad& c) { return halves<s16>(a, b, 1, 1, [&](s64 x, s64 y, int n) { return x * y + get<s32>(c, n); }); }
inline Quad mpyh(const Quad& a, const Quad& b) { return halves<s16>(a, b, 0, 1, [](s64 x, s64 y, int) { return u64(x * y) << 16; }); }
inline Quad mpys(const Quad& a, const Quad& b) { return halves<s16>(a, b, 1, 1, [](s64 x, s64 y, int) { return s16(u64(x * y) >> 16); }); }
inline Quad mpyhh(const Quad& a, const Quad& b) { return halves<s16>(a, b, 0, 0, [](s64 x, s64 y, int) { return x * y; }); }
inline Quad mpyhha(const Quad& a, const Quad& b, const Quad& t) { return halves<s16>(a, b, 0, 0, [&](s64 x, s64 y, int n) { return x * y + get<s32>(t, n); }); }
inline Quad mpyhhu(const Quad& a, const Quad& b) { return halves<u16>(a, b, 0, 0, [](s64 x, s64 y, int) { return x * y; }); }
inline Quad mpyhhau(const Quad& a, const Quad& b, const Quad& t) { return halves<u16>(a, b, 0, 0, [&](s64 x, s64 y, int n) { return x * y + s64(get<u32>(t, n)); }); }
inline Quad clz(const Quad& a) { return with<u32>(a, [](u32 x) { u32 n = 0; while (n < 32 && !(x >> (31 - n) & 1)) ++n; return n; }); }
inline Quad cntb(const Quad& a) { return with<u8>(a, [](u32 x) { u32 n = 0; for (; x; x >>= 1) n += x & 1; return n; }); }
inline Quad avgb(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return (x + y + 1) >> 1; }); }
inline Quad absdb(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return x > y ? x - y : y - x; }); }
inline Quad sumb(const Quad& a, const Quad& b) {
    return each<u16>([&](int n) { const Quad& q = n % 2 ? a : b; const int w = n / 2 * 4; return q.b[w] + q.b[w + 1] + q.b[w + 2] + q.b[w + 3]; });
}
inline Quad xsbh(const Quad& a) { return with<u16>(a, [](u32 x) { return s16(s8(x)); }); }
inline Quad xshw(const Quad& a) { return with<u32>(a, [](u32 x) { return s32(s16(x)); }); }
inline Quad xswd(const Quad& a) { return with<u64>(a, [](u64 x) { return s64(s32(x)); }); }

// ---- bits
inline Quad and_(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return x & y; }); }
inline Quad andc(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return x & ~y; }); }
inline Quad or_(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return x | y; }); }
inline Quad orc(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return x | ~y; }); }
inline Quad xor_(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return x ^ y; }); }
inline Quad nand(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return ~(x & y); }); }
inline Quad nor(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return ~(x | y); }); }
inline Quad eqv(const Quad& a, const Quad& b) { return with<u8>(a, b, [](u32 x, u32 y) { return ~(x ^ y); }); }
inline Quad andbi(const Quad& a, s32 i) { return with<u8>(a, [&](u32 x) { return x & u32(i); }); }
inline Quad andhi(const Quad& a, s32 i) { return with<u16>(a, [&](u32 x) { return x & u32(i); }); }
inline Quad andi(const Quad& a, s32 i) { return with<u32>(a, [&](u32 x) { return x & u32(i); }); }
inline Quad orbi(const Quad& a, s32 i) { return with<u8>(a, [&](u32 x) { return x | u32(i); }); }
inline Quad orhi(const Quad& a, s32 i) { return with<u16>(a, [&](u32 x) { return x | u32(i); }); }
inline Quad ori(const Quad& a, s32 i) { return with<u32>(a, [&](u32 x) { return x | u32(i); }); }
inline Quad xorbi(const Quad& a, s32 i) { return with<u8>(a, [&](u32 x) { return x ^ u32(i); }); }
inline Quad xorhi(const Quad& a, s32 i) { return with<u16>(a, [&](u32 x) { return x ^ u32(i); }); }
inline Quad xori(const Quad& a, s32 i) { return with<u32>(a, [&](u32 x) { return x ^ u32(i); }); }
inline Quad orx(const Quad& a) { return first(get<u32>(a, 0) | get<u32>(a, 1) | get<u32>(a, 2) | get<u32>(a, 3)); }
inline Quad selb(const Quad& a, const Quad& b, const Quad& c) { return with<u8>(a, b, c, [](u32 x, u32 y, u32 z) { return (z & y) | (~z & x); }); }
inline Quad fsm(const Quad& a) { return each<u32>([&](int n) { return get<u32>(a, 0) >> (3 - n) & 1 ? ~0u : 0; }); }
inline Quad fsmh(const Quad& a) { return each<u16>([&](int n) { return get<u32>(a, 0) >> (7 - n) & 1 ? ~0u : 0; }); }
inline Quad fsmb(const Quad& a) { return each<u8>([&](int n) { return get<u32>(a, 0) >> (15 - n) & 1 ? ~0u : 0; }); }
template <class T> Quad gather(const Quad& a) { u32 v = 0; for (int n = 0; n < int(16 / sizeof(T)); ++n) v = v << 1 | (get<T>(a, n) & 1); return first(v); }
inline Quad gb(const Quad& a) { return gather<u32>(a); }
inline Quad gbh(const Quad& a) { return gather<u16>(a); }
inline Quad gbb(const Quad& a) { return gather<u8>(a); }

// ---- any bytes
inline Quad shufb(const Quad& a, const Quad& b, const Quad& c) {
    return with<u8>(c, [&](u32 s) -> u32 {
        if (s >> 6 == 2) return 0x00;
        if (s >> 5 == 6) return 0xFF;
        if (s >> 5 == 7) return 0x80;
        return s & 0x10 ? b.b[s & 15] : a.b[s & 15];
    });
}
inline Quad insertion(u32 address, int size) {                          // the element of `size` bytes at that place takes the last bytes of the scalar's slot
    Quad r;
    for (int n = 0; n < 16; ++n) r.b[n] = u8(0x10 + n);
    const int at = int(address & 15) / size * size, from = size < 4 ? 4 - size : 0;
    for (int n = 0; n < size; ++n) r.b[at + n] = u8(from + n);
    return r;
}
inline Quad cbd(const Quad& a, s32 i) { return insertion(get<u32>(a, 0) + u32(i), 1); }
inline Quad chd(const Quad& a, s32 i) { return insertion(get<u32>(a, 0) + u32(i), 2); }
inline Quad cwd(const Quad& a, s32 i) { return insertion(get<u32>(a, 0) + u32(i), 4); }
inline Quad cdd(const Quad& a, s32 i) { return insertion(get<u32>(a, 0) + u32(i), 8); }
inline Quad cbx(const Quad& a, const Quad& b) { return cbd(a, get<s32>(b, 0)); }
inline Quad chx(const Quad& a, const Quad& b) { return chd(a, get<s32>(b, 0)); }
inline Quad cwx(const Quad& a, const Quad& b) { return cwd(a, get<s32>(b, 0)); }
inline Quad cdx(const Quad& a, const Quad& b) { return cdd(a, get<s32>(b, 0)); }

// ---- shifts, in 64 bits, where a count that is too large needs no thought
inline u64 left(u64 x, u32 n) { return x << n; }
inline u64 right(u64 x, u32 n) { return x >> n; }
inline Quad shl(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 n) { return left(x, n & 63); }); }
inline Quad shlh(const Quad& a, const Quad& b) { return with<u16>(a, b, [](u32 x, u32 n) { return left(x, n & 31); }); }
inline Quad rot(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 n) { return right(u64(x) << 32 | x, 32 - (n & 31)); }); }
inline Quad roth(const Quad& a, const Quad& b) { return with<u16>(a, b, [](u32 x, u32 n) { return right(x << 16 | x, 16 - (n & 15)); }); }
inline Quad rotm(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 n) { return right(x, -n & 63); }); }
inline Quad rothm(const Quad& a, const Quad& b) { return with<u16>(a, b, [](u32 x, u32 n) { return right(x, -n & 31); }); }
inline Quad rotma(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 n) { return s64(s32(x)) >> (-n & 63); }); }
inline Quad rotmah(const Quad& a, const Quad& b) { return with<u16>(a, b, [](u32 x, u32 n) { return s64(s16(x)) >> (-n & 31); }); }
inline Quad count(s32 i) { return each<u32>([&](int) { return i; }); }
inline Quad count_h(s32 i) { return each<u16>([&](int) { return i; }); }
inline Quad shli(const Quad& a, s32 i) { return shl(a, count(i)); }
inline Quad shlhi(const Quad& a, s32 i) { return shlh(a, count_h(i)); }
inline Quad roti(const Quad& a, s32 i) { return rot(a, count(i)); }
inline Quad rothi(const Quad& a, s32 i) { return roth(a, count_h(i)); }
inline Quad rotmi(const Quad& a, s32 i) { return rotm(a, count(i)); }
inline Quad rothmi(const Quad& a, s32 i) { return rothm(a, count_h(i)); }
inline Quad rotmai(const Quad& a, s32 i) { return rotma(a, count(i)); }
inline Quad rotmahi(const Quad& a, s32 i) { return rotmah(a, count_h(i)); }

// The quadword, bit by bit: bit 0 is the first of the first byte. Each bit comes from `by` places further on; round the end, or 0 from outside.
inline Quad moved(const Quad& a, int by, bool round) {
    Quad r;
    for (int n = 0; n < 128; ++n) {
        const int from = round ? (n + by + 128) % 128 : n + by;
        if (from >= 0 && from < 128 && (a.b[from / 8] >> (7 - from % 8) & 1)) r.b[n / 8] |= u8(0x80 >> (n % 8));
    }
    return r;
}
inline Quad shlqbii(const Quad& a, s32 i) { return moved(a, i & 7, false); }
inline Quad shlqbyi(const Quad& a, s32 i) { return moved(a, (i & 31) * 8, false); }
inline Quad rotqbii(const Quad& a, s32 i) { return moved(a, i & 7, true); }
inline Quad rotqbyi(const Quad& a, s32 i) { return moved(a, (i & 15) * 8, true); }
inline Quad rotqmbii(const Quad& a, s32 i) { return moved(a, -(-i & 7), false); }
inline Quad rotqmbyi(const Quad& a, s32 i) { return moved(a, -(-i & 31) * 8, false); }
inline Quad shlqbi(const Quad& a, const Quad& b) { return shlqbii(a, get<u8>(b, 3)); }
inline Quad shlqby(const Quad& a, const Quad& b) { return shlqbyi(a, get<u8>(b, 3)); }
inline Quad shlqbybi(const Quad& a, const Quad& b) { return shlqbyi(a, get<u8>(b, 3) >> 3); }
inline Quad rotqbi(const Quad& a, const Quad& b) { return rotqbii(a, get<u8>(b, 3)); }
inline Quad rotqby(const Quad& a, const Quad& b) { return rotqbyi(a, get<u8>(b, 3)); }
inline Quad rotqbybi(const Quad& a, const Quad& b) { return rotqbyi(a, get<u8>(b, 3) >> 3); }
inline Quad rotqmbi(const Quad& a, const Quad& b) { return rotqmbii(a, get<u8>(b, 3)); }
inline Quad rotqmby(const Quad& a, const Quad& b) { return rotqmbyi(a, get<u8>(b, 3)); }
inline Quad rotqmbybi(const Quad& a, const Quad& b) { return rotqmbyi(a, get<u8>(b, 3) >> 3); }

// ---- comparisons
template <class T, class F> Quad where(const Quad& a, const Quad& b, F f) { return each<T>([&](int n) { return f(get<T>(a, n), get<T>(b, n)) ? ~T(0) : T(0); }); }
template <class T> Quad equal(const Quad& a, const Quad& b) { return where<T>(a, b, [](T x, T y) { return x == y; }); }
template <class T> Quad greater(const Quad& a, const Quad& b) { return where<T>(a, b, [](T x, T y) { return x > y; }); }
template <class T> Quad all(s32 i) { return each<T>([&](int) { return i; }); }
inline Quad ceqb(const Quad& a, const Quad& b) { return equal<u8>(a, b); }
inline Quad ceqh(const Quad& a, const Quad& b) { return equal<u16>(a, b); }
inline Quad ceq(const Quad& a, const Quad& b) { return equal<u32>(a, b); }
inline Quad cgtb(const Quad& a, const Quad& b) { return greater<s8>(a, b); }
inline Quad cgth(const Quad& a, const Quad& b) { return greater<s16>(a, b); }
inline Quad cgt(const Quad& a, const Quad& b) { return greater<s32>(a, b); }
inline Quad clgtb(const Quad& a, const Quad& b) { return greater<u8>(a, b); }
inline Quad clgth(const Quad& a, const Quad& b) { return greater<u16>(a, b); }
inline Quad clgt(const Quad& a, const Quad& b) { return greater<u32>(a, b); }
inline Quad ceqbi(const Quad& a, s32 i) { return ceqb(a, all<u8>(i)); }
inline Quad ceqhi(const Quad& a, s32 i) { return ceqh(a, all<u16>(i)); }
inline Quad ceqi(const Quad& a, s32 i) { return ceq(a, all<u32>(i)); }
inline Quad cgtbi(const Quad& a, s32 i) { return cgtb(a, all<u8>(i)); }
inline Quad cgthi(const Quad& a, s32 i) { return cgth(a, all<u16>(i)); }
inline Quad cgti(const Quad& a, s32 i) { return cgt(a, all<u32>(i)); }
inline Quad clgtbi(const Quad& a, s32 i) { return clgtb(a, all<u8>(i)); }
inline Quad clgthi(const Quad& a, s32 i) { return clgth(a, all<u16>(i)); }
inline Quad clgti(const Quad& a, s32 i) { return clgt(a, all<u32>(i)); }

}  // namespace nue::legacy::cell_spu::reference

#include "reference_float.hpp"
#include "reference_flags.hpp"
