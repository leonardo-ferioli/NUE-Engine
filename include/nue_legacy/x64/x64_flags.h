// Integer arithmetic and logic with the status flags they define: add adc sub sbb cmp and or xor test inc dec neg mul imul div idiv, and the image of the flags that
// lahf, sahf, pushfq and popfq use. Written with src/legacy/x64/recomp/emit_integer.cpp. Included by x64_context.h, after X64Context and x64_memory.h.
//
// Every helper takes `live`: the flags somebody reads (X64_F_*, the bits of RFLAGS). The others are left as they were, and since the argument is a constant the code
// for them disappears. T is the unsigned type of the operand's width. The flags follow the AMD64 manual (volume 3); the undefined ones are left alone.
#ifndef NUE_LEGACY_X64_FLAGS_H
#define NUE_LEGACY_X64_FLAGS_H

enum X64Flag : uint32_t { X64_F_CF = 1u << 0, X64_F_PF = 1u << 2, X64_F_AF = 1u << 4, X64_F_ZF = 1u << 6, X64_F_SF = 1u << 7, X64_F_DF = 1u << 10, X64_F_OF = 1u << 11 };

template <class T> X64_INLINE uint8_t x64_msb(T v) { return uint8_t(uint64_t(v) >> (sizeof(T) * 8 - 1)); }
X64_INLINE uint8_t x64_parity(uint8_t v) { return uint8_t(0x9669u >> ((v ^ (v >> 4)) & 15) & 1); }      // 1: an even number of bits is set

// ZF, SF and PF of a result.
template <class T> X64_INLINE void x64_result_flags(X64Context& c, T r, uint32_t live) {
    if (live & X64_F_ZF) c.zf = r == 0;
    if (live & X64_F_SF) c.sf = x64_msb(r);
    if (live & X64_F_PF) c.pf = x64_parity(uint8_t(r));
}

template <class T> X64_INLINE T x64_add(X64Context& c, T a, T b, uint32_t live) {
    const T r = T(a + b);
    if (live & X64_F_CF) c.cf = r < a;
    if (live & X64_F_OF) c.of = x64_msb(T((a ^ r) & (b ^ r)));
    if (live & X64_F_AF) c.af = uint8_t((a ^ b ^ r) >> 4 & 1);
    x64_result_flags(c, r, live);
    return r;
}
template <class T> X64_INLINE T x64_adc(X64Context& c, T a, T b, uint32_t live) {
    const uint8_t carry = c.cf;
    const T r = T(a + b + carry);
    if (live & X64_F_CF) c.cf = r < a || (carry && r == a);
    if (live & X64_F_OF) c.of = x64_msb(T((a ^ r) & (b ^ r)));
    if (live & X64_F_AF) c.af = uint8_t((a ^ b ^ r) >> 4 & 1);
    x64_result_flags(c, r, live);
    return r;
}
template <class T> X64_INLINE T x64_sub(X64Context& c, T a, T b, uint32_t live) {      // cmp is the same without its result
    const T r = T(a - b);
    if (live & X64_F_CF) c.cf = a < b;
    if (live & X64_F_OF) c.of = x64_msb(T((a ^ b) & (a ^ r)));
    if (live & X64_F_AF) c.af = uint8_t((a ^ b ^ r) >> 4 & 1);
    x64_result_flags(c, r, live);
    return r;
}
template <class T> X64_INLINE T x64_sbb(X64Context& c, T a, T b, uint32_t live) {
    const uint8_t borrow = c.cf;
    const T r = T(a - b - borrow);
    if (live & X64_F_CF) c.cf = a < b || (borrow && a == b);
    if (live & X64_F_OF) c.of = x64_msb(T((a ^ b) & (a ^ r)));
    if (live & X64_F_AF) c.af = uint8_t((a ^ b ^ r) >> 4 & 1);
    x64_result_flags(c, r, live);
    return r;
}
template <class T> X64_INLINE T x64_inc(X64Context& c, T a, uint32_t live) { return x64_add<T>(c, a, T(1), live & ~uint32_t(X64_F_CF)); }      // CF stays
template <class T> X64_INLINE T x64_dec(X64Context& c, T a, uint32_t live) { return x64_sub<T>(c, a, T(1), live & ~uint32_t(X64_F_CF)); }
template <class T> X64_INLINE T x64_neg(X64Context& c, T a, uint32_t live) { return x64_sub<T>(c, T(0), a, live); }

template <class T> X64_INLINE T x64_logic(X64Context& c, T r, uint32_t live) {         // flags of and, or, xor, test: the operation is done by the caller
    if (live & X64_F_CF) c.cf = 0;
    if (live & X64_F_OF) c.of = 0;
    x64_result_flags(c, r, live);
    return r;
}
template <class T> X64_INLINE T x64_and(X64Context& c, T a, T b, uint32_t live) { return x64_logic<T>(c, T(a & b), live); }
template <class T> X64_INLINE T x64_or(X64Context& c, T a, T b, uint32_t live) { return x64_logic<T>(c, T(a | b), live); }
template <class T> X64_INLINE T x64_xor(X64Context& c, T a, T b, uint32_t live) { return x64_logic<T>(c, T(a ^ b), live); }

// ---------------------------------------------------------------------------------------------------- multiplication
template <class T> struct X64Wide;                     // the types of twice the width, and the signed ones
template <> struct X64Wide<uint8_t> { using Signed = int8_t; using U = uint16_t; using S = int16_t; };
template <> struct X64Wide<uint16_t> { using Signed = int16_t; using U = uint32_t; using S = int32_t; };
template <> struct X64Wide<uint32_t> { using Signed = int32_t; using U = uint64_t; using S = int64_t; };
template <> struct X64Wide<uint64_t> { using Signed = int64_t; using U = unsigned __int128; using S = __int128; };

// The register pair of mul, imul and div: ax for bytes, else (d:a) of the width.
template <class T> X64_INLINE void x64_set_pair(X64Context& c, T high, T low) {
    if constexpr (sizeof(T) == 1) x64_set16(c.r[X64_RAX], uint16_t(high << 8 | low));
    else if constexpr (sizeof(T) == 2) { x64_set16(c.r[X64_RAX], low); x64_set16(c.r[X64_RDX], high); }
    else { c.r[X64_RAX] = low; c.r[X64_RDX] = high; }
}
template <class T> X64_INLINE void x64_mul(X64Context& c, T b, uint32_t live) {
    using U = typename X64Wide<T>::U;
    const U r = U(U(T(c.r[X64_RAX])) * U(b));
    const T high = T(r >> (sizeof(T) * 8));
    if (live & X64_F_CF) c.cf = high != 0;
    if (live & X64_F_OF) c.of = high != 0;
    x64_set_pair<T>(c, high, T(r));
}
template <class T> X64_INLINE T x64_imul(X64Context& c, T a, T b, uint32_t live) {     // two and three operands: the low half
    using W = X64Wide<T>;
    const typename W::S r = typename W::S(typename W::S(typename W::Signed(a)) * typename W::S(typename W::Signed(b)));
    const bool lost = r != typename W::S(typename W::Signed(T(r)));
    if (live & X64_F_CF) c.cf = lost;
    if (live & X64_F_OF) c.of = lost;
    return T(r);
}
template <class T> X64_INLINE void x64_imul_pair(X64Context& c, T b, uint32_t live) {  // one operand: the whole product
    using W = X64Wide<T>;
    const typename W::S r = typename W::S(typename W::S(typename W::Signed(T(c.r[X64_RAX]))) * typename W::S(typename W::Signed(b)));
    const bool lost = r != typename W::S(typename W::Signed(T(r)));
    if (live & X64_F_CF) c.cf = lost;
    if (live & X64_F_OF) c.of = lost;
    x64_set_pair<T>(c, T(typename W::U(r) >> (sizeof(T) * 8)), T(r));
}

// ---------------------------------------------------------------------------------------------------- division
// 128 by 64 bits, for high < d: the quotient fits. Not __int128: that division is a call into a library that clang does not link on Windows.
inline uint64_t x64_divide128(uint64_t high, uint64_t low, uint64_t d, uint64_t& remainder) {
    if (high == 0) { remainder = low % d; return low / d; }
    uint64_t quotient = 0;
    for (int i = 0; i < 64; ++i) {
        const bool carry = high >> 63;
        high = high << 1 | low >> 63;
        low <<= 1;
        quotient <<= 1;
        if (carry || high >= d) { high -= d; quotient |= 1; }
    }
    remainder = high;
    return quotient;
}
[[noreturn]] void x64_trap(X64Context& c, uint64_t address, const char* why);
// The flags are undefined after a division, so none is touched. A quotient that does not fit is the processor's divide error, as is a divisor of 0.
template <class T> inline void x64_div(X64Context& c, T d, uint64_t address) {
    if constexpr (sizeof(T) == 8) {
        if (c.r[X64_RDX] >= d) x64_trap(c, address, "divide error");                   // also d == 0
        uint64_t remainder;
        const uint64_t quotient = x64_divide128(c.r[X64_RDX], c.r[X64_RAX], d, remainder);
        c.r[X64_RAX] = quotient;
        c.r[X64_RDX] = remainder;
    } else {
        using U = typename X64Wide<T>::U;
        U n;
        if constexpr (sizeof(T) == 1) n = U(c.r[X64_RAX]);
        else n = U(U(T(c.r[X64_RDX])) << (sizeof(T) * 8) | T(c.r[X64_RAX]));
        if (d == 0 || U(n / d) > U(T(~T(0)))) x64_trap(c, address, "divide error");
        x64_set_pair<T>(c, T(n % d), T(n / d));
    }
}
template <class T> inline void x64_idiv(X64Context& c, T divisor, uint64_t address) {
    using W = X64Wide<T>;
    if constexpr (sizeof(T) == 8) {
        uint64_t high = c.r[X64_RDX], low = c.r[X64_RAX];
        const bool negative = high >> 63, opposite = negative != bool(divisor >> 63);
        if (negative) { low = 0 - low; high = ~high + (low == 0); }
        const uint64_t d = divisor >> 63 ? 0 - divisor : divisor;
        if (high >= d) x64_trap(c, address, "divide error");
        uint64_t remainder;
        const uint64_t quotient = x64_divide128(high, low, d, remainder);
        if (quotient > (opposite ? 1ull << 63 : (1ull << 63) - 1)) x64_trap(c, address, "divide error");
        c.r[X64_RAX] = opposite ? 0 - quotient : quotient;
        c.r[X64_RDX] = negative ? 0 - remainder : remainder;
    } else {
        using S = int64_t;                             // wide enough for every quotient of a 64-bit dividend but one, which is refused first
        S n;
        if constexpr (sizeof(T) == 1) n = int16_t(c.r[X64_RAX]);
        else n = S(typename W::S(typename W::U(typename W::U(T(c.r[X64_RDX])) << (sizeof(T) * 8) | T(c.r[X64_RAX]))));
        const S d = typename W::Signed(divisor);
        if (d == 0 || (d == -1 && n == INT64_MIN)) x64_trap(c, address, "divide error");
        const S quotient = n / d;
        if (quotient != S(typename W::Signed(T(quotient)))) x64_trap(c, address, "divide error");
        x64_set_pair<T>(c, T(n % d), T(quotient));
    }
}

// ---------------------------------------------------------------------------------------------------- the flags as a word
X64_INLINE uint64_t x64_flags_word(const X64Context& c) {                              // what pushfq stores: interrupts enabled, bit 1 always set
    return uint64_t(c.cf) | 2 | uint64_t(c.pf) << 2 | uint64_t(c.af) << 4 | uint64_t(c.zf) << 6 | uint64_t(c.sf) << 7 | 1u << 9 | uint64_t(c.df) << 10 | uint64_t(c.of) << 11;
}
X64_INLINE void x64_set_low_flags(X64Context& c, uint8_t v) {                          // sahf
    c.cf = v & 1; c.pf = v >> 2 & 1; c.af = v >> 4 & 1; c.zf = v >> 6 & 1; c.sf = v >> 7 & 1;
}
X64_INLINE void x64_set_flags_word(X64Context& c, uint64_t v) { x64_set_low_flags(c, uint8_t(v)); c.df = v >> 10 & 1; c.of = v >> 11 & 1; }     // popfq

#endif  // NUE_LEGACY_X64_FLAGS_H
