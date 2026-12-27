// The x87 unit (X64Context::st, ftop, ftag, fcw, fsw). MMX, which shares its registers, is in x64_mmx.h. Written with src/legacy/x64/recomp/emit_x87.cpp (package x64-emit-x87).
// Included by x64_context.h, after X64Context and x64_memory.h.
//
// What the bytes mean. st[p] is physical register p; st(i) is st[(ftop + i) & 7], and mm3 is st[3] whatever ftop is.
//   bytes 0 to 7     the significand of the 80-bit format, its leading 1 included; for MMX, the whole register (X64St::mm)
//   bytes 8 and 9    sign (bit 15) and exponent (bits 0 to 14), little-endian: with the first eight, what `fstp tbyte` stores. An MMX instruction that writes a register puts FFFF
//   bytes 10 to 15   0
//   ftop             0 to 7. Every MMX instruction sets it to 0, emms too
//   ftag             bit p: st[p] is in use. What is in a register that is not stays there, as in the processor. An MMX instruction sets it to FF, emms to 0
//   fsw              the exception flags (bits 0 to 5), the stack fault (6), C0 C1 C2 (8 to 10), C3 (14). The top of the stack and the summary bits 7 and 15 are 0 here: they follow
//                    from ftop, and from the flags that fcw does not mask
//   fcw              as fldcw leaves it: bit 6 set, bits 7 and 13 to 15 clear
//
// Results are the processor's to the last bit, with the exception flags and C1, for everything but the functions that no processor rounds exactly (fsin fcos fsincos fptan fpatan
// f2xm1 fyl2x fyl2xp1): those are the host's double functions, right to about 52 of the 64 bits. Correct rounding is Berkeley SoftFloat's (src/legacy/x64/third_party/softfloat).
// Every exception is answered as if it were masked: the flag is set and the instruction gives the default result; nothing stops the program. See recomp/notes/x87.md.
#ifndef NUE_LEGACY_X64_X87_H
#define NUE_LEGACY_X64_X87_H

#include <bit>
#include <cmath>
#include <limits>

enum X64X87Status : uint32_t {
    X64_X87_IE = 0x01, X64_X87_DE = 0x02, X64_X87_ZE = 0x04, X64_X87_OE = 0x08, X64_X87_UE = 0x10, X64_X87_PE = 0x20, X64_X87_SF = 0x40,
    X64_X87_C0 = 0x100, X64_X87_C1 = 0x200, X64_X87_C2 = 0x400, X64_X87_C3 = 0x4000,
    X64_X87_STACK = X64_X87_IE | X64_X87_SF,                         // a register that is empty and should not be, or the other way round (then with C1)
    X64_X87_UNORDERED = X64_X87_C0 | X64_X87_C2 | X64_X87_C3
};

// ---------------------------------------------------------------------------------------------------- values
struct X64F80 {
    uint64_t m;                      // significand; bit 63 is its leading 1
    uint16_t se;                     // sign and exponent
    uint16_t from_denormal;          // 1: a denormal float or double before it was widened, which is what an instruction that calculates with it reports
};
inline constexpr uint64_t kX64F80One = 1ull << 63, kX64F80Quiet = 1ull << 62;
inline constexpr X64F80 kX64Indefinite = {kX64F80One | kX64F80Quiet, 0xFFFF, 0};         // the NaN that stands for "no answer"

constexpr X64F80 x64_f80(bool negative, int32_t exponent, uint64_t m) { return {m, uint16_t((negative ? 0x8000 : 0) | exponent), 0}; }
constexpr uint32_t x64_f80_exponent(const X64F80& v) { return v.se & 0x7FFFu; }
constexpr bool x64_f80_negative(const X64F80& v) { return (v.se & 0x8000) != 0; }
constexpr bool x64_f80_zero(const X64F80& v) { return x64_f80_exponent(v) == 0 && v.m == 0; }
constexpr bool x64_f80_infinite(const X64F80& v) { return x64_f80_exponent(v) == 0x7FFF && v.m == kX64F80One; }
constexpr bool x64_f80_nan(const X64F80& v) { return x64_f80_exponent(v) == 0x7FFF && v.m > kX64F80One; }
constexpr bool x64_f80_signalling(const X64F80& v) { return x64_f80_nan(v) && !(v.m & kX64F80Quiet); }
constexpr bool x64_f80_denormal(const X64F80& v) { return (x64_f80_exponent(v) == 0 && v.m != 0) || v.from_denormal; }
constexpr bool x64_f80_unsupported(const X64F80& v) { return x64_f80_exponent(v) != 0 && !(v.m & kX64F80One); }      // no leading 1: the 8087 knew them, its successors refuse
constexpr X64F80 x64_f80_quiet(const X64F80& v) { return {v.m | kX64F80Quiet, v.se, 0}; }
constexpr X64F80 x64_f80_with_sign(const X64F80& v, bool negative) { return {v.m, uint16_t((v.se & 0x7FFF) | (negative ? 0x8000 : 0)), v.from_denormal}; }
// A denormal whose leading bit is set has the value that exponent 1 would give it.
constexpr X64F80 x64_f80_canonical(const X64F80& v) { return {v.m, uint16_t(v.se | (x64_f80_exponent(v) == 0 && (v.m & kX64F80One) ? 1 : 0)), 0}; }

// A finite value that is not 0 as m / 2^63 * 2^exponent, with the leading bit of m set.
struct X64F80Parts { int32_t exponent; uint64_t m; };
inline X64F80Parts x64_f80_parts(const X64F80& v) {
    const int32_t e = x64_f80_exponent(v) ? int32_t(x64_f80_exponent(v)) : 1;
    const unsigned n = unsigned(std::countl_zero(v.m));
    return {e - int32_t(n) - 0x3FFF, v.m << n};
}

inline X64F80 x64_f80_from_int(int64_t v) {
    if (v == 0) return {};
    const uint64_t m = v < 0 ? 0 - uint64_t(v) : uint64_t(v);
    const unsigned n = unsigned(std::countl_zero(m));
    return x64_f80(v < 0, 0x3FFF + 63 - int32_t(n), m << n);
}
// Floats and doubles by their bits. A signalling NaN stays one: which NaN a sum gives depends on it.
inline X64F80 x64_f80_widen(bool negative, uint32_t exponent, uint64_t fraction, uint32_t largest, int32_t bias) {     // fraction: its first bit is bit 62
    if (exponent == largest) return x64_f80(negative, 0x7FFF, kX64F80One | fraction);
    if (exponent) return x64_f80(negative, int32_t(exponent) - bias + 0x3FFF, kX64F80One | fraction);
    if (!fraction) return x64_f80(negative, 0, 0);
    const unsigned n = unsigned(std::countl_zero(fraction));
    X64F80 r = x64_f80(negative, 1 - bias + 0x3FFF - int32_t(n), fraction << n);
    r.from_denormal = 1;
    return r;
}
inline X64F80 x64_f80_from_f32(uint32_t v) { return x64_f80_widen(v >> 31, v >> 23 & 0xFF, uint64_t(v & 0x7FFFFF) << 40, 0xFF, 127); }
inline X64F80 x64_f80_from_f64(uint64_t v) { return x64_f80_widen(v >> 63, uint32_t(v >> 52 & 0x7FF), (v & 0xFFFFFFFFFFFFFull) << 11, 0x7FF, 1023); }
inline X64F80 x64_f80_from_double(double v) { uint64_t bits; std::memcpy(&bits, &v, 8); return x64_f80_from_f64(bits); }
inline X64F80 x64_f80_load(uint64_t address) { X64F80 v{}; v.m = X64_LOAD(uint64_t, address); v.se = X64_LOAD(uint16_t, address + 8); return v; }
inline void x64_f80_store(uint64_t address, const X64F80& v) { X64_STORE(uint64_t, address, v.m); X64_STORE(uint16_t, address + 8, v.se); }

// What rounds (third_party/softfloat/nue/x87_rounding.c). `control`: a control word. The answer: exception flags and C1. The values are canonical and none is unsupported.
enum X64F80Operation : uint32_t { X64_FADD, X64_FSUB, X64_FMUL, X64_FDIV, X64_FSQRT, X64_FRNDINT };      // the last two take `a` alone
extern "C" {
uint32_t x64_f80_operation(uint32_t operation, const X64F80* a, const X64F80* b, uint16_t control, X64F80* r);
uint32_t x64_f80_round(uint32_t negative, int32_t exponent, uint64_t m, uint16_t control, X64F80* r);     // m / 2^63 * 2^(exponent - 0x3FFF), whatever the exponent is, in 64 bits
uint32_t x64_f80_to_f32(const X64F80* a, uint16_t control, uint32_t* r);
uint32_t x64_f80_to_f64(const X64F80* a, uint16_t control, uint64_t* r);
uint32_t x64_f80_to_i64(const X64F80* a, uint16_t control, int64_t* r);
}
inline constexpr uint16_t kX64ControlNearest = 0x037F, kX64ControlTruncate = 0x0F7F;                       // 64 bits

// A calculation with everything the processor does around it.
inline X64F80 x64_f80_calculate(uint32_t operation, const X64F80& a, const X64F80& b, uint16_t control, uint32_t& flags) {
    flags = X64_X87_IE;
    if (x64_f80_unsupported(a) || x64_f80_unsupported(b)) return kX64Indefinite;
    const bool denormal = (x64_f80_denormal(a) || x64_f80_denormal(b)) && !x64_f80_nan(a) && !x64_f80_nan(b);
    const X64F80 x = x64_f80_canonical(a), y = x64_f80_canonical(b);
    X64F80 r{};
    flags = x64_f80_operation(operation, &x, &y, control, &r);
    if (denormal && !(flags & (X64_X87_IE | X64_X87_ZE))) flags |= X64_X87_DE;       // the others are found before it
    return r;
}
// What comes out when an operand is a NaN: the NaN, quiet; of two, the quiet one, else the one with the larger significand, else the positive one.
inline X64F80 x64_f80_of_nans(const X64F80& a, const X64F80& b, uint32_t& flags) {
    const bool sa = x64_f80_signalling(a), sb = x64_f80_signalling(b);
    flags = sa || sb ? X64_X87_IE : 0;
    if (!x64_f80_nan(b)) return x64_f80_quiet(a);
    if (!x64_f80_nan(a)) return x64_f80_quiet(b);
    if (sa != sb) return x64_f80_quiet(sa ? b : a);
    if (a.m != b.m) return x64_f80_quiet(a.m > b.m ? a : b);
    return x64_f80_quiet(x64_f80_negative(a) ? b : a);
}
// C0, C2 and C3 of a against b, and the exceptions.
inline uint32_t x64_f80_compare(const X64F80& a, const X64F80& b, bool quiet) {
    if (x64_f80_unsupported(a) || x64_f80_unsupported(b)) return X64_X87_UNORDERED | X64_X87_IE;
    if (x64_f80_nan(a) || x64_f80_nan(b)) return X64_X87_UNORDERED | (!quiet || x64_f80_signalling(a) || x64_f80_signalling(b) ? X64_X87_IE : 0);
    const uint32_t flags = x64_f80_denormal(a) || x64_f80_denormal(b) ? X64_X87_DE : 0;
    if (x64_f80_zero(a) && x64_f80_zero(b)) return flags | X64_X87_C3;
    if (x64_f80_negative(a) != x64_f80_negative(b)) return flags | (x64_f80_negative(a) ? X64_X87_C0 : 0);
    const uint32_t ea = x64_f80_exponent(a) ? x64_f80_exponent(a) : 1, eb = x64_f80_exponent(b) ? x64_f80_exponent(b) : 1;
    if (ea == eb && a.m == b.m) return flags | X64_X87_C3;
    const bool smaller = ea != eb ? ea < eb : a.m < b.m;
    return flags | (smaller != x64_f80_negative(a) ? X64_X87_C0 : 0);
}

// ---------------------------------------------------------------------------------------------------- the stack
X64_INLINE bool x64_st_used(const X64Context& c, unsigned i) { return (c.ftag >> ((c.ftop + i) & 7) & 1) != 0; }
X64_INLINE X64F80 x64_st(const X64Context& c, unsigned i) {
    const X64St& r = c.st[(c.ftop + i) & 7];
    X64F80 v{};
    std::memcpy(&v.m, r.b, 8);
    std::memcpy(&v.se, r.b + 8, 2);
    return v;
}
X64_INLINE void x64_set_st(X64Context& c, unsigned i, const X64F80& v) {
    const unsigned p = (c.ftop + i) & 7;
    std::memset(c.st[p].b, 0, sizeof c.st[p].b);
    std::memcpy(c.st[p].b, &v.m, 8);
    std::memcpy(c.st[p].b + 8, &v.se, 2);
    c.ftag |= uint8_t(1u << p);
}
X64_INLINE void x64_st_free(X64Context& c, unsigned i) { c.ftag &= uint8_t(~(1u << ((c.ftop + i) & 7))); }
X64_INLINE void x64_st_pop(X64Context& c) { x64_st_free(c, 0); c.ftop = (c.ftop + 1) & 7; }
// Exceptions stay until fnclex; C1 is each instruction's own.
X64_INLINE void x64_x87_report(X64Context& c, uint32_t flags) { c.fsw = uint16_t((c.fsw & ~uint32_t(X64_X87_C1)) | flags); }

// Pushes a value, with the flags that making it raised. Onto a register in use: the indefinite value, and the stack fault alone.
inline void x64_fld(X64Context& c, const X64F80& v, uint32_t flags = 0) {
    const bool overflow = x64_st_used(c, 7);
    x64_x87_report(c, overflow ? X64_X87_STACK | X64_X87_C1 : flags);
    c.ftop = (c.ftop + 7) & 7;
    x64_set_st(c, 0, overflow ? kX64Indefinite : v);
}
inline void x64_fld_float(X64Context& c, const X64F80& v) {          // from a float or a double: that is a conversion, and reports what it meets
    const bool signalling = x64_f80_signalling(v);
    x64_fld(c, signalling ? x64_f80_quiet(v) : v, signalling ? X64_X87_IE : v.from_denormal ? X64_X87_DE : 0);
}
inline void x64_fld_st(X64Context& c, unsigned i) {
    if (x64_st_used(c, i)) { x64_fld(c, x64_st(c, i)); return; }
    x64_x87_report(c, X64_X87_STACK);
    c.ftop = (c.ftop + 7) & 7;
    x64_set_st(c, 0, kX64Indefinite);
}
// fldl2t and its kin: the constant cut to 64 bits, and one more in the last place when the rounding asks for it.
inline void x64_fld_constant(X64Context& c, uint16_t exponent, uint64_t m, bool nearest_is_above) {
    const unsigned rounding = c.fcw >> 10 & 3;
    x64_fld(c, x64_f80(false, exponent, m + (rounding == 2 || (rounding == 0 && nearest_is_above))));
}

// fst and fstp to memory: the value to store. The instruction that pops does it after the store.
template <class T> inline T x64_fst_float(X64Context& c) {           // uint32_t: a float, uint64_t: a double, by their bits
    constexpr bool single = sizeof(T) == 4;
    T r = single ? T(0xFFC00000u) : T(0xFFF8000000000000ull);
    uint32_t flags = X64_X87_STACK;
    if (x64_st_used(c, 0)) {
        const X64F80 v = x64_f80_canonical(x64_st(c, 0));
        if (x64_f80_unsupported(v)) flags = X64_X87_IE;
        else if constexpr (single) flags = x64_f80_to_f32(&v, c.fcw, &r);
        else flags = x64_f80_to_f64(&v, c.fcw, &r);
    }
    x64_x87_report(c, flags);
    return r;
}
inline void x64_fst_f80(X64Context& c, uint64_t address) {
    const bool used = x64_st_used(c, 0);
    x64_x87_report(c, used ? 0 : X64_X87_STACK);
    x64_f80_store(address, used ? x64_st(c, 0) : kX64Indefinite);
}
inline void x64_fst_st(X64Context& c, unsigned i) {
    const bool used = x64_st_used(c, 0);
    x64_x87_report(c, used ? 0 : X64_X87_STACK);
    x64_set_st(c, i, used ? x64_st(c, 0) : kX64Indefinite);
}
inline void x64_fst_st_unchecked(X64Context& c, unsigned i) { if (x64_st_used(c, 0)) x64_fst_st(c, i); else x64_x87_report(c, 0); }
// st(0) as an integer from -largest - 1 to largest. The smallest stands for what does not fit.
inline int64_t x64_st_to_integer(X64Context& c, int64_t largest, uint16_t control) {
    int64_t r = -largest - 1;
    uint32_t flags = X64_X87_STACK;
    if (x64_st_used(c, 0)) {
        const X64F80 v = x64_f80_canonical(x64_st(c, 0));
        flags = X64_X87_IE;
        if (!x64_f80_unsupported(v)) {
            int64_t n;
            const uint32_t met = x64_f80_to_i64(&v, control, &n);
            if (!(met & X64_X87_IE) && n >= -largest - 1 && n <= largest) { r = n; flags = met; }
        }
    }
    x64_x87_report(c, flags);
    return r;
}
template <class S> inline S x64_fist(X64Context& c) { return S(x64_st_to_integer(c, std::numeric_limits<S>::max(), c.fcw)); }
template <class S> inline S x64_fisttp(X64Context& c) { return S(x64_st_to_integer(c, std::numeric_limits<S>::max(), kX64ControlTruncate)); }       // the instruction pops after it

// Eighteen decimal digits, two per byte, and a byte with the sign.
inline void x64_fbld(X64Context& c, uint64_t address) {
    uint64_t n = 0;
    for (int i = 8; i >= 0; --i) { const uint8_t digits = X64_LOAD(uint8_t, address + unsigned(i)); n = n * 100 + (digits >> 4) * 10u + (digits & 15u); }
    x64_fld(c, x64_f80_with_sign(x64_f80_from_int(int64_t(n)), X64_LOAD(uint8_t, address + 9) >> 7));
}
inline void x64_fbst(X64Context& c, uint64_t address) {
    constexpr int64_t kLimit = 1000000000000000000;
    const bool negative = x64_f80_negative(x64_st(c, 0)), used = x64_st_used(c, 0);
    const uint32_t before = c.fsw;
    const int64_t n = x64_st_to_integer(c, INT64_MAX, c.fcw);
    if (!used || n <= -kLimit || n >= kLimit) {                      // INT64_MIN among them: what the conversion says when it cannot
        c.fsw = uint16_t((before & ~uint32_t(X64_X87_C1)) | (used ? X64_X87_IE : X64_X87_STACK));
        for (unsigned i = 0; i < 10; ++i) X64_STORE(uint8_t, address + i, i < 7 ? 0x00 : i == 7 ? 0xC0 : 0xFF);
        return;
    }
    uint64_t rest = n < 0 ? 0 - uint64_t(n) : uint64_t(n);
    for (unsigned i = 0; i < 9; ++i, rest /= 100) X64_STORE(uint8_t, address + i, rest % 100 / 10 << 4 | rest % 10);
    X64_STORE(uint8_t, address + 9, negative ? 0x80 : 0);
}

inline void x64_fxch(X64Context& c, unsigned i) {
    const bool full = x64_st_used(c, 0) && x64_st_used(c, i);
    const X64F80 a = x64_st_used(c, 0) ? x64_st(c, 0) : kX64Indefinite, b = x64_st_used(c, i) ? x64_st(c, i) : kX64Indefinite;
    x64_x87_report(c, full ? 0 : X64_X87_STACK);
    x64_set_st(c, i, a);
    x64_set_st(c, 0, b);
}
inline void x64_fcmov(X64Context& c, unsigned i, bool condition) {
    if (!x64_st_used(c, 0) || !x64_st_used(c, i)) { x64_x87_report(c, X64_X87_STACK); x64_set_st(c, 0, kX64Indefinite); }        // whatever the condition says
    else if (condition) x64_set_st(c, 0, x64_st(c, i));
}
inline void x64_ffree(X64Context& c, unsigned i) { x64_x87_report(c, 0); x64_st_free(c, i); }
inline void x64_fincstp(X64Context& c) { x64_x87_report(c, 0); c.ftop = (c.ftop + 1) & 7; }
inline void x64_fdecstp(X64Context& c) { x64_x87_report(c, 0); c.ftop = (c.ftop + 7) & 7; }

// ---------------------------------------------------------------------------------------------------- arithmetic
// st(to) = st(to) op st(from), or st(from) op st(to) when `reversed`.
inline void x64_farith(X64Context& c, uint32_t operation, bool reversed, unsigned to, unsigned from) {
    X64F80 r = kX64Indefinite;
    uint32_t flags = X64_X87_STACK;
    if (x64_st_used(c, to) && x64_st_used(c, from)) r = x64_f80_calculate(operation, x64_st(c, reversed ? from : to), x64_st(c, reversed ? to : from), c.fcw, flags);
    x64_x87_report(c, flags);
    x64_set_st(c, to, r);
}
inline void x64_farith_with(X64Context& c, uint32_t operation, bool reversed, const X64F80& v) {      // st(0) and a value from memory
    X64F80 r = kX64Indefinite;
    uint32_t flags = X64_X87_STACK;
    if (x64_st_used(c, 0)) r = reversed ? x64_f80_calculate(operation, v, x64_st(c, 0), c.fcw, flags) : x64_f80_calculate(operation, x64_st(c, 0), v, c.fcw, flags);
    x64_x87_report(c, flags);
    x64_set_st(c, 0, r);
}
inline void x64_fsqrt(X64Context& c) { x64_farith_with(c, X64_FSQRT, false, X64F80{}); }
inline void x64_frndint(X64Context& c) { x64_farith_with(c, X64_FRNDINT, false, X64F80{}); }
inline void x64_fsign(X64Context& c, uint16_t keep, uint16_t flip) {                                  // fabs, fchs: the sign and nothing else, of a NaN too
    const bool used = x64_st_used(c, 0);
    X64F80 v = used ? x64_st(c, 0) : kX64Indefinite;
    if (used) v.se = uint16_t((v.se & keep) ^ flip);
    x64_x87_report(c, used ? 0 : X64_X87_STACK);
    x64_set_st(c, 0, v);
}
inline void x64_fabs(X64Context& c) { x64_fsign(c, 0x7FFF, 0); }
inline void x64_fchs(X64Context& c) { x64_fsign(c, 0xFFFF, 0x8000); }

inline void x64_fcom_with(X64Context& c, const X64F80& v, bool quiet = false, bool used = true) {
    const uint32_t r = used && x64_st_used(c, 0) ? x64_f80_compare(x64_st(c, 0), v, quiet) : X64_X87_UNORDERED | X64_X87_STACK;
    c.fsw = uint16_t((c.fsw & ~uint32_t(X64_X87_UNORDERED | X64_X87_C1)) | r);
}
inline void x64_fcom(X64Context& c, unsigned i, bool quiet) { x64_fcom_with(c, x64_st(c, i), quiet, x64_st_used(c, i)); }
inline void x64_ftst(X64Context& c) { x64_fcom_with(c, X64F80{}); }
inline void x64_fcomi(X64Context& c, unsigned i, bool quiet, uint32_t live) {
    const bool used = x64_st_used(c, 0) && x64_st_used(c, i);
    const uint32_t r = used ? x64_f80_compare(x64_st(c, 0), x64_st(c, i), quiet) : X64_X87_UNORDERED | X64_X87_STACK, flags = r & ~uint32_t(X64_X87_UNORDERED);
    if (used) c.fsw = uint16_t(c.fsw | flags);                       // AMD's processors leave C1 here; Intel's clear it
    else x64_x87_report(c, flags);
    if (live & X64_F_CF) c.cf = (r & X64_X87_C0) != 0;
    if (live & X64_F_PF) c.pf = (r & X64_X87_C2) != 0;
    if (live & X64_F_ZF) c.zf = (r & X64_X87_C3) != 0;
    if (live & X64_F_OF) c.of = 0;
    if (live & X64_F_SF) c.sf = 0;
    if (live & X64_F_AF) c.af = 0;
}
inline void x64_fxam(X64Context& c) {
    const X64F80 v = x64_st(c, 0);
    const uint32_t kind = !x64_st_used(c, 0) ? X64_X87_C3 | X64_X87_C0 : x64_f80_unsupported(v) ? 0 : x64_f80_nan(v) ? X64_X87_C0 : x64_f80_infinite(v) ? X64_X87_C2 | X64_X87_C0
                        : x64_f80_zero(v) ? X64_X87_C3 : x64_f80_denormal(v) ? X64_X87_C3 | X64_X87_C2 : uint32_t(X64_X87_C2);
    c.fsw = uint16_t((c.fsw & ~uint32_t(X64_X87_UNORDERED | X64_X87_C1)) | kind | (x64_f80_negative(v) ? X64_X87_C1 : 0));
}

// st(0) times 2 to the power st(1), whose fraction does not count.
inline void x64_fscale(X64Context& c) {
    const X64F80 a = x64_st(c, 0), b = x64_st(c, 1);
    const bool sa = x64_f80_negative(a), sb = x64_f80_negative(b);
    const uint32_t denormal = x64_f80_denormal(a) || x64_f80_denormal(b) ? X64_X87_DE : 0;
    X64F80 r = kX64Indefinite;
    uint32_t flags = X64_X87_IE;
    if (!x64_st_used(c, 0) || !x64_st_used(c, 1)) flags = X64_X87_STACK;
    else if (x64_f80_unsupported(a) || x64_f80_unsupported(b)) {}
    else if (x64_f80_nan(a) || x64_f80_nan(b)) r = x64_f80_of_nans(a, b, flags);
    else if (x64_f80_infinite(b)) {
        if (sb ? !x64_f80_infinite(a) : !x64_f80_zero(a)) { r = sb ? x64_f80(sa, 0, 0) : x64_f80(sa, 0x7FFF, kX64F80One); flags = denormal; }          // else 0 times infinity
    } else if (x64_f80_infinite(a) || x64_f80_zero(a)) { r = a; flags = denormal; }
    else {
        int32_t n = 0;
        if (!x64_f80_zero(b)) {
            const X64F80Parts scale = x64_f80_parts(b);
            n = scale.exponent < 0 ? 0 : scale.exponent >= 16 ? 0x10000 : int32_t(scale.m >> (63 - scale.exponent));                                    // 2^16 is out of every range
            if (sb) n = -n;
        }
        const X64F80Parts value = x64_f80_parts(a);
        flags = x64_f80_round(sa, value.exponent + 0x3FFF + n, value.m, c.fcw, &r) | denormal;
    }
    x64_x87_report(c, flags);
    x64_set_st(c, 0, r);
}
// st(0) becomes its exponent, and its significand, from 1 to 2, is pushed.
inline void x64_fxtract(X64Context& c) {
    const X64F80 a = x64_st(c, 0);
    X64F80 exponent = kX64Indefinite, significand = kX64Indefinite;
    uint32_t flags = X64_X87_IE;
    if (!x64_st_used(c, 0)) flags = X64_X87_STACK;
    else if (x64_st_used(c, 7)) flags = X64_X87_STACK | X64_X87_C1;
    else if (x64_f80_unsupported(a)) {}
    else if (x64_f80_nan(a)) exponent = significand = x64_f80_of_nans(a, a, flags);
    else if (x64_f80_infinite(a)) { exponent = x64_f80(false, 0x7FFF, kX64F80One); significand = a; flags = 0; }
    else if (x64_f80_zero(a)) { exponent = x64_f80(true, 0x7FFF, kX64F80One); significand = a; flags = X64_X87_ZE; }
    else {
        const X64F80Parts parts = x64_f80_parts(a);
        exponent = x64_f80_from_int(parts.exponent);
        significand = x64_f80(x64_f80_negative(a), 0x3FFF, parts.m);
        flags = x64_f80_denormal(a) ? X64_X87_DE : 0;
    }
    x64_x87_report(c, flags);
    x64_set_st(c, 0, exponent);
    c.ftop = (c.ftop + 7) & 7;
    x64_set_st(c, 0, significand);
}
// The remainder of st(0) by st(1), exact. The quotient is cut (fprem) or the nearest whole number (fprem1), and its three lowest bits go to C0, C3 and C1. When it has more than 63 bits
// only part of the work is done and C2 says so: the program asks again.
inline void x64_fprem(X64Context& c, bool nearest) {
    const X64F80 a = x64_st(c, 0), b = x64_st(c, 1);
    const auto fault = [&](const X64F80& r, uint32_t flags) {        // C0 and C3 stay as they were
        c.fsw = uint16_t((c.fsw & ~uint32_t(X64_X87_C1 | X64_X87_C2)) | flags);
        x64_set_st(c, 0, r);
    };
    if (!x64_st_used(c, 0) || !x64_st_used(c, 1)) { fault(kX64Indefinite, X64_X87_STACK); return; }
    if (x64_f80_unsupported(a) || x64_f80_unsupported(b)) { fault(kX64Indefinite, X64_X87_IE); return; }
    if (x64_f80_nan(a) || x64_f80_nan(b)) { uint32_t flags; const X64F80 r = x64_f80_of_nans(a, b, flags); fault(r, flags); return; }
    if (x64_f80_infinite(a) || x64_f80_zero(b)) { fault(kX64Indefinite, X64_X87_IE); return; }

    X64F80 r = x64_f80_canonical(a);
    uint32_t status = x64_f80_denormal(a) || x64_f80_denormal(b) ? X64_X87_DE : 0;
    if (!x64_f80_zero(a) && !x64_f80_infinite(b)) {
        const X64F80Parts x = x64_f80_parts(a), y = x64_f80_parts(b);
        const int32_t distance = x.exponent - y.exponent;
        bool negative = x64_f80_negative(a);
        uint64_t rest = 0, quotient = 0;                             // rest / 2^63 * 2^exponent
        int32_t exponent = y.exponent;
        bool changed = true;
        if (distance >= 0) {
            const int32_t steps = distance < 64 ? distance : (distance & 31) | 32;       // as far as the processor goes at a time
            rest = x.m;
            if (rest >= y.m) { rest -= y.m; quotient = 1; }
            for (int32_t i = 0; i < steps; ++i) {
                const bool carry = rest >> 63;
                rest <<= 1;
                quotient <<= 1;
                if (carry || rest >= y.m) { rest -= y.m; quotient |= 1; }
            }
            exponent = x.exponent - steps;
            if (distance >= 64) status |= X64_X87_C2;
            else if (nearest && (rest > y.m - rest || (rest == y.m - rest && (quotient & 1)))) { rest = y.m - rest; ++quotient; negative = !negative; }
        } else if (nearest && distance == -1 && x.m > y.m) {         // more than half of st(1): one less
            rest = y.m - (x.m - y.m);
            exponent = x.exponent;
            quotient = 1;
            negative = !negative;
        } else changed = false;
        if (!(status & X64_X87_C2)) status |= (quotient & 4 ? X64_X87_C0 : 0) | (quotient & 2 ? X64_X87_C3 : 0) | (quotient & 1 ? X64_X87_C1 : 0);
        if (changed && rest == 0) r = x64_f80(x64_f80_negative(a), 0, 0);
        else if (changed) {
            const int32_t n = std::countl_zero(rest);
            x64_f80_round(negative, exponent + 0x3FFF - n, rest << n, kX64ControlNearest, &r);       // exact: it only finds its place among the denormals
        }
    }
    c.fsw = uint16_t((c.fsw & ~uint32_t(X64_X87_UNORDERED | X64_X87_C1)) | status);
    x64_set_st(c, 0, r);
}

// ---------------------------------------------------------------------------------------------------- the functions that are not exact
// They are calculated here in the 80-bit format around one call of a double function whose argument is small, so that huge and tiny numbers work too. Always "inexact", as in the
// processor; C1 is 0.
inline constexpr X64F80 kX64F80Unit = {kX64F80One, 0x3FFF, 0}, kX64F80Half = {kX64F80One, 0x3FFE, 0}, kX64F80Pi = {0xC90FDAA22168C235ull, 0x4000, 0},
                        kX64F80HalfPi = {0xC90FDAA22168C235ull, 0x3FFF, 0}, kX64F80Ln2 = {0xB17217F7D1CF79ACull, 0x3FFE, 0}, kX64F80Log2E = {0xB8AA3B295C17F0BCull, 0x3FFF, 0};
inline X64F80 x64_f80_near(uint32_t operation, const X64F80& a, const X64F80& b) { uint32_t flags; return x64_f80_calculate(operation, a, b, kX64ControlNearest, flags); }
inline double x64_f80_double(const X64F80& v) { uint64_t bits; double r; x64_f80_to_f64(&v, kX64ControlNearest, &bits); std::memcpy(&r, &bits, 8); return r; }
inline X64F80 x64_f80_negated(X64F80 v, bool negate = true) { v.se ^= negate ? 0x8000 : 0; return v; }
inline bool x64_f80_tiny(const X64F80& v) { return x64_f80_exponent(v) < 0x3FFF - 32; }              // its square does not reach the 64 bits of v
inline uint32_t x64_f80_inexact(const X64F80& r, uint32_t flags) { return flags | X64_X87_PE | (x64_f80_exponent(r) == 0 && r.m ? X64_X87_UE : 0); }

// |v| below 2^63 less the nearest multiple of pi / 2, which has the 66 bits that the processor's has; and that multiple, of which only the lowest two bits count.
inline X64F80 x64_f80_quarter_turns(const X64F80& v, unsigned& turns) {
    const X64F80Parts x = x64_f80_parts(v);
    turns = 0;
    if (x.exponent < -1) return x64_f80_with_sign(x64_f80_canonical(v), false);
    using Wide = unsigned __int128;
    constexpr Wide kQuarter = Wide(3) << 64 | 0x243F6A8885A308D3ull;                                  // pi / 2 in units of 2^-65
    Wide rest = x.m;                                                                                  // so is this, after exponent + 2 steps
    for (int32_t i = 0; i < x.exponent + 2; ++i) {
        rest <<= 1;
        turns <<= 1;
        if (rest >= kQuarter) { rest -= kQuarter; turns |= 1; }
    }
    const bool negative = rest > kQuarter - rest;
    if (negative) { rest = kQuarter - rest; ++turns; }
    if (rest == 0) return {};
    int32_t exponent = 63 - 65;
    uint64_t m = uint64_t(rest);
    if (rest >> 64) { m = uint64_t(rest >> 1); ++exponent; }                                          // 65 bits at most
    const int32_t n = std::countl_zero(m);
    return x64_f80(negative, exponent - n + 0x3FFF, m << n);
}
enum X64Trig : uint32_t { X64_SIN, X64_COS, X64_SINCOS, X64_TAN };
inline void x64_ftrig(X64Context& c, X64Trig what) {
    const bool pushes = what == X64_SINCOS || what == X64_TAN;
    const X64F80 v = x64_st(c, 0);
    X64F80 first = kX64Indefinite, second = kX64Indefinite;                                           // what takes the place of st(0), what is pushed on it
    uint32_t flags = X64_X87_IE;
    if (!x64_st_used(c, 0)) flags = X64_X87_STACK;
    else if (pushes && x64_st_used(c, 7)) flags = X64_X87_STACK | X64_X87_C1;
    else if (x64_f80_unsupported(v) || x64_f80_infinite(v)) {}
    else if (x64_f80_nan(v)) first = second = x64_f80_of_nans(v, v, flags);
    else if (x64_f80_zero(v)) { first = what == X64_COS ? kX64F80Unit : v; second = kX64F80Unit; flags = 0; }
    else if (x64_f80_exponent(v) >= 0x3FFF + 63) { c.fsw = uint16_t((c.fsw & ~uint32_t(X64_X87_C1)) | X64_X87_C2); return; }      // too large: nothing is done, and C2 says so
    else {
        unsigned turns;
        const X64F80 rest = x64_f80_quarter_turns(v, turns);
        X64F80 sine = rest, cosine = kX64F80Unit;
        if (!x64_f80_tiny(rest)) { const double r = x64_f80_double(rest); sine = x64_f80_from_double(std::sin(r)); cosine = x64_f80_from_double(std::cos(r)); }
        if (turns & 1) { const X64F80 old = sine; sine = cosine; cosine = x64_f80_negated(old); }
        if (turns & 2) { sine = x64_f80_negated(sine); cosine = x64_f80_negated(cosine); }
        sine = x64_f80_negated(sine, x64_f80_negative(v));
        first = what == X64_COS ? cosine : what == X64_TAN ? x64_f80_near(X64_FDIV, sine, cosine) : sine;
        second = what == X64_TAN ? kX64F80Unit : cosine;
        flags = x64_f80_inexact(first, x64_f80_denormal(v) ? X64_X87_DE : 0);
    }
    c.fsw = uint16_t((c.fsw & ~uint32_t(X64_X87_C1 | X64_X87_C2)) | flags);
    x64_set_st(c, 0, first);
    if (!pushes) return;
    c.ftop = (c.ftop + 7) & 7;
    x64_set_st(c, 0, second);
}
inline void x64_f2xm1(X64Context& c) {                               // 2^st(0) - 1, from -1 to 1
    const X64F80 v = x64_st(c, 0);
    X64F80 r = kX64Indefinite;
    uint32_t flags = X64_X87_IE;
    if (!x64_st_used(c, 0)) flags = X64_X87_STACK;
    else if (x64_f80_unsupported(v)) {}
    else if (x64_f80_nan(v)) r = x64_f80_of_nans(v, v, flags);
    else if (x64_f80_infinite(v)) { r = x64_f80_negative(v) ? x64_f80_negated(kX64F80Unit) : v; flags = 0; }
    else if (x64_f80_zero(v)) { r = v; flags = 0; }
    else {
        if (x64_f80_exponent(v) >= 0x3FFF) r = v.m == kX64F80One && v.se == 0xBFFF ? x64_f80_negated(kX64F80Half) : v;       // -1 and 1; beyond them AMD's processors leave the operand
        else {
            const X64F80 u = x64_f80_near(X64_FMUL, v, kX64F80Ln2);
            if (x64_f80_tiny(v)) r = x64_f80_near(X64_FADD, u, x64_f80_near(X64_FMUL, u, x64_f80_near(X64_FMUL, u, kX64F80Half)));
            else r = x64_f80_from_double(std::expm1(x64_f80_double(u)));
        }
        flags = x64_f80_inexact(r, x64_f80_denormal(v) ? X64_X87_DE : 0);
    }
    x64_x87_report(c, flags);
    x64_set_st(c, 0, r);
}
// f(st(0), st(1)) takes the place of st(1), and st(0) goes. `f` gets neither NaNs nor patterns that the unit refuses, and in `flags` whether one of the two is a denormal.
template <class F> inline void x64_f_of_two(X64Context& c, F f) {
    const X64F80 x = x64_st(c, 0), y = x64_st(c, 1);
    X64F80 r = kX64Indefinite;
    uint32_t flags = X64_X87_IE;
    if (!x64_st_used(c, 0) || !x64_st_used(c, 1)) flags = X64_X87_STACK;
    else if (x64_f80_unsupported(x) || x64_f80_unsupported(y)) {}
    else if (x64_f80_nan(x) || x64_f80_nan(y)) r = x64_f80_of_nans(x, y, flags);
    else { flags = x64_f80_denormal(x) || x64_f80_denormal(y) ? X64_X87_DE : 0; r = f(x, y, flags); }
    x64_x87_report(c, flags);
    x64_set_st(c, 1, r);
    x64_st_pop(c);
}
inline X64F80 x64_f80_invalid(uint32_t& flags) { flags = X64_X87_IE; return kX64Indefinite; }

inline X64F80 x64_f80_atan2(const X64F80& x, const X64F80& y, uint32_t& flags) {
    const bool left = x64_f80_negative(x), negative = x64_f80_negative(y);
    const auto angle = [&](const X64F80& v) { flags = x64_f80_inexact(v, flags); return x64_f80_negated(v, negative); };
    if (x64_f80_infinite(y)) return angle(!x64_f80_infinite(x) ? kX64F80HalfPi : left ? X64F80{0x96CBE3F9990E91A8ull, 0x4000, 0} : X64F80{kX64F80Pi.m, 0x3FFE, 0});      // 3/4 pi, pi/4
    if (x64_f80_infinite(x) || x64_f80_zero(y)) return left ? angle(kX64F80Pi) : x64_f80(negative, 0, 0);
    if (x64_f80_zero(x)) return angle(kX64F80HalfPi);
    const X64F80 across = x64_f80_with_sign(x, false), up = x64_f80_with_sign(y, false);
    const bool steep = (x64_f80_compare(across, up, true) & X64_X87_C0) != 0;
    const X64F80 slope = steep ? x64_f80_near(X64_FDIV, across, up) : x64_f80_near(X64_FDIV, up, across);              // at most 1
    X64F80 r = x64_f80_tiny(slope) ? slope : x64_f80_from_double(std::atan(x64_f80_double(slope)));
    if (steep) r = x64_f80_near(left ? X64_FADD : X64_FSUB, kX64F80HalfPi, r);
    else if (left) r = x64_f80_near(X64_FSUB, kX64F80Pi, r);
    else if (x64_f80_zero(r)) flags |= X64_X87_UE;                   // less than the smallest denormal
    return angle(r);
}
// log2(1 + d), d above -1 and in the range of a double, or as small as the format goes.
inline X64F80 x64_f80_log2_near_one(const X64F80& d) {
    if (!x64_f80_tiny(d)) return x64_f80_near(X64_FMUL, x64_f80_from_double(std::log1p(x64_f80_double(d))), kX64F80Log2E);
    return x64_f80_near(X64_FMUL, x64_f80_near(X64_FSUB, d, x64_f80_near(X64_FMUL, d, x64_f80_near(X64_FMUL, d, kX64F80Half))), kX64F80Log2E);
}
inline X64F80 x64_f80_log2(const X64F80& v) {                        // v is finite and above 0
    X64F80Parts parts = x64_f80_parts(v);
    X64F80 near_one = x64_f80(false, 0x3FFF, parts.m);
    if (parts.m > 0xB504F333F9DE6484ull) { near_one.se = 0x3FFE; ++parts.exponent; }                                    // from the root of 1/2 to the root of 2
    const X64F80 d = x64_f80_near(X64_FSUB, near_one, kX64F80Unit), whole = x64_f80_from_int(parts.exponent);
    return x64_f80_zero(d) ? whole : x64_f80_near(X64_FADD, whole, x64_f80_log2_near_one(d));
}
inline X64F80 x64_f80_times_log(const X64F80& y, const X64F80& log, uint32_t& flags) {
    uint32_t met;
    const X64F80 r = x64_f80_calculate(X64_FMUL, y, log, kX64ControlNearest, met);
    flags = x64_f80_inexact(r, flags | (met & (X64_X87_OE | X64_X87_UE)));
    return r;
}
inline X64F80 x64_f80_y_log2_x(const X64F80& x, const X64F80& y, uint32_t& flags) {
    const bool negative = x64_f80_negative(y), below = x64_f80_exponent(x) < 0x3FFF, one = x.se == 0x3FFF && x.m == kX64F80One;
    if (x64_f80_infinite(x)) return x64_f80_negative(x) || x64_f80_zero(y) ? x64_f80_invalid(flags) : x64_f80(negative, 0x7FFF, kX64F80One);
    if (x64_f80_infinite(y)) return (x64_f80_negative(x) && !x64_f80_zero(x)) || one ? x64_f80_invalid(flags) : x64_f80(negative != below, 0x7FFF, kX64F80One);
    if (x64_f80_zero(x)) {
        if (x64_f80_zero(y)) return x64_f80_invalid(flags);
        flags = X64_X87_ZE;
        return x64_f80(!negative, 0x7FFF, kX64F80One);
    }
    if (x64_f80_negative(x)) return x64_f80_invalid(flags);
    if (x64_f80_zero(y)) return x64_f80(negative != below, 0, 0);
    if (one) return x64_f80(negative, 0, 0);
    return x64_f80_times_log(y, x64_f80_log2(x), flags);
}
inline X64F80 x64_f80_y_log2_x_and_1(const X64F80& x, const X64F80& y, uint32_t& flags) {
    const bool opposite = x64_f80_negative(x) != x64_f80_negative(y);
    if (x64_f80_infinite(x)) return x64_f80_negative(x) || x64_f80_zero(y) ? x64_f80_invalid(flags) : x64_f80(opposite, 0x7FFF, kX64F80One);
    if (x64_f80_infinite(y)) return x64_f80_zero(x) ? x64_f80_invalid(flags) : x64_f80(opposite, 0x7FFF, kX64F80One);
    if (x64_f80_zero(x) || x64_f80_zero(y)) return x64_f80(opposite, 0, 0);
    if (x64_f80_exponent(x) >= 0x3FFF) {                             // the instruction is not defined here; below -1 AMD's processors leave x
        if (x64_f80_negative(x)) { flags = x64_f80_inexact(x, flags); return x; }
        return x64_f80_times_log(y, x64_f80_log2(x64_f80_near(X64_FADD, x, kX64F80Unit)), flags);
    }
    if (!x64_f80_tiny(x)) return x64_f80_times_log(y, x64_f80_log2_near_one(x), flags);
    // y * x * log2(e) (1 - x / 2): x * log2(e) alone can be too small for the format, so the exponents go apart.
    const X64F80Parts xp = x64_f80_parts(x), yp = x64_f80_parts(y);
    const X64F80 slope = x64_f80_near(X64_FMUL, x64_f80_near(X64_FSUB, kX64F80Unit, x64_f80_near(X64_FMUL, x, kX64F80Half)), kX64F80Log2E);
    const X64F80 product = x64_f80_near(X64_FMUL, x64_f80_near(X64_FMUL, x64_f80(false, 0x3FFF, xp.m), slope), x64_f80(false, 0x3FFF, yp.m));
    X64F80 r;
    const uint32_t met = x64_f80_round(opposite, int32_t(x64_f80_exponent(product)) + xp.exponent + yp.exponent, product.m, kX64ControlNearest, &r);
    flags = x64_f80_inexact(r, flags | (met & (X64_X87_OE | X64_X87_UE)));
    return r;
}
inline void x64_fpatan(X64Context& c) { x64_f_of_two(c, &x64_f80_atan2); }
inline void x64_fyl2x(X64Context& c) { x64_f_of_two(c, &x64_f80_y_log2_x); }
inline void x64_fyl2xp1(X64Context& c) { x64_f_of_two(c, &x64_f80_y_log2_x_and_1); }

// ---------------------------------------------------------------------------------------------------- control
inline uint16_t x64_fnstsw(const X64Context& c) {                    // the status word as the program sees it
    return uint16_t(c.fsw | (c.ftop & 7) << 11 | (c.fsw & ~c.fcw & 0x3F ? 0x8080 : 0));
}
inline void x64_set_fsw(X64Context& c, uint16_t v) { c.fsw = v & 0x477F; c.ftop = v >> 11 & 7; }
inline void x64_fldcw(X64Context& c, uint16_t v) { c.fcw = uint16_t((v & 0x1F3F) | 0x40); }
inline void x64_fnclex(X64Context& c) { c.fsw &= 0x4700; }
inline void x64_fninit(X64Context& c) { c.fcw = 0x037F; c.fsw = 0; c.ftop = 0; c.ftag = 0; }

// The tag word of fnstenv: two bits per physical register, 0 a number, 1 zero, 2 anything else, 3 empty. Loading one takes only "empty" from it; fxsave's has one bit, as ftag.
inline uint16_t x64_x87_tag_word(const X64Context& c) {
    uint32_t word = 0;
    for (unsigned p = 0; p < 8; ++p) {
        const X64F80 v = x64_st(c, p - c.ftop);
        const uint32_t e = x64_f80_exponent(v);
        word |= (!(c.ftag >> p & 1) ? 3u : x64_f80_zero(v) ? 1u : e == 0 || e == 0x7FFF || x64_f80_unsupported(v) ? 2u : 0u) << 2 * p;
    }
    return uint16_t(word);
}
inline void x64_set_x87_tag_word(X64Context& c, uint16_t word) { c.ftag = 0; for (unsigned p = 0; p < 8; ++p) if ((word >> 2 * p & 3) != 3) c.ftag |= uint8_t(1u << p); }

// The environment: seven items of 4 bytes, or of 2 with an operand size prefix. Where the last instruction and its operand were is not kept: 0.
template <class Item> inline void x64_fnstenv(X64Context& c, uint64_t address) {
    constexpr uint32_t above = sizeof(Item) == 4 ? 0xFFFF0000u : 0;
    const uint32_t items[7] = {above | c.fcw, above | x64_fnstsw(c), above | x64_x87_tag_word(c), 0, 0, 0, above};
    for (unsigned i = 0; i < 7; ++i) X64_STORE(Item, address + i * sizeof(Item), items[i]);
    c.fcw |= 0x3F;
}
template <class Item> inline void x64_fldenv(X64Context& c, uint64_t address) {
    x64_fldcw(c, X64_LOAD(uint16_t, address));
    x64_set_fsw(c, X64_LOAD(uint16_t, address + sizeof(Item)));
    x64_set_x87_tag_word(c, X64_LOAD(uint16_t, address + 2 * sizeof(Item)));
}
// The same and the eight registers, from st(0) to st(7), 10 bytes each.
template <class Item> inline void x64_fnsave(X64Context& c, uint64_t address) {
    x64_fnstenv<Item>(c, address);
    for (unsigned i = 0; i < 8; ++i) x64_f80_store(address + 7 * sizeof(Item) + 10 * i, x64_st(c, i));
    x64_fninit(c);
}
template <class Item> inline void x64_frstor(X64Context& c, uint64_t address) {
    x64_fldenv<Item>(c, address);
    const uint8_t tags = c.ftag;
    for (unsigned i = 0; i < 8; ++i) x64_set_st(c, i, x64_f80_load(address + 7 * sizeof(Item) + 10 * i));
    c.ftag = tags;
}

#endif  // NUE_LEGACY_X64_X87_H
