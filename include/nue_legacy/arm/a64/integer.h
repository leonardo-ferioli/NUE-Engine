// Integer instructions whose meaning a C++ expression does not have: flags, division, wide products, bit tricks. T is uint32_t or uint64_t.
#pragma once
#include "nue_legacy/arm/a64/context.h"

namespace nue::legacy::arm {

template <class T> inline T a64_adds(A64Context& c, T a, T b, uint32_t carry = 0) {
    T r;
    const bool c1 = __builtin_add_overflow(a, b, &r), c2 = __builtin_add_overflow(r, T(carry), &r);
    c.n = uint8_t(r >> (sizeof(T) * 8 - 1));
    c.z = r == 0;
    c.c = c1 || c2;
    c.o = uint8_t((~(a ^ b) & (a ^ r)) >> (sizeof(T) * 8 - 1));
    return r;
}
template <class T> inline T a64_subs(A64Context& c, T a, T b) { return a64_adds<T>(c, a, T(~b), 1); }           // the carry means: no borrow
template <class T> inline T a64_ands(A64Context& c, T a, T b) {
    const T r = a & b;
    c.n = uint8_t(r >> (sizeof(T) * 8 - 1));
    c.z = r == 0;
    c.c = c.o = 0;
    return r;
}
inline void a64_set_flags(A64Context& c, uint32_t nzcv) { c.n = nzcv >> 3 & 1; c.z = nzcv >> 2 & 1; c.c = nzcv >> 1 & 1; c.o = nzcv & 1; }
inline uint32_t a64_flags(const A64Context& c) { return uint32_t(c.n) << 3 | uint32_t(c.z) << 2 | uint32_t(c.c) << 1 | c.o; }

inline uint32_t a64_udiv(uint32_t a, uint32_t b) { return b ? a / b : 0; }
inline uint64_t a64_udiv(uint64_t a, uint64_t b) { return b ? a / b : 0; }
inline uint32_t a64_sdiv(uint32_t a, uint32_t b) { return !b ? 0 : b == ~0u ? 0u - a : uint32_t(int32_t(a) / int32_t(b)); }
inline uint64_t a64_sdiv(uint64_t a, uint64_t b) { return !b ? 0 : b == ~0ull ? 0ull - a : uint64_t(int64_t(a) / int64_t(b)); }
inline uint64_t a64_umulh(uint64_t a, uint64_t b) { return uint64_t((unsigned __int128)a * b >> 64); }
inline uint64_t a64_smulh(uint64_t a, uint64_t b) { return uint64_t(__int128(int64_t(a)) * int64_t(b) >> 64); }
template <class T> inline T a64_ror(T v, uint32_t n) { n &= sizeof(T) * 8 - 1; return n ? T(v >> n | v << (sizeof(T) * 8 - n)) : v; }
inline uint32_t a64_clz(uint32_t v) { return v ? uint32_t(__builtin_clz(v)) : 32; }
inline uint64_t a64_clz(uint64_t v) { return v ? uint64_t(__builtin_clzll(v)) : 64; }
inline uint32_t a64_cls(uint32_t v) { return uint32_t(__builtin_clrsb(int32_t(v))); }                           // the bits below the sign that are like it: 31 for 0 and -1
inline uint64_t a64_cls(uint64_t v) { return uint64_t(__builtin_clrsbll(int64_t(v))); }
inline uint32_t a64_rbit(uint32_t v) { return __builtin_bitreverse32(v); }
inline uint64_t a64_rbit(uint64_t v) { return __builtin_bitreverse64(v); }
inline uint32_t a64_rev(uint32_t v) { return __builtin_bswap32(v); }
inline uint64_t a64_rev(uint64_t v) { return __builtin_bswap64(v); }
template <class T> inline T a64_rev16(T v) { constexpr T low = T(0x00FF00FF00FF00FFull); return T((v >> 8 & low) | (v & low) << 8); }          // in each halfword
inline uint64_t a64_rev32(uint64_t v) { return a64_ror(__builtin_bswap64(v), 32); }                             // in each word

}  // namespace nue::legacy::arm
