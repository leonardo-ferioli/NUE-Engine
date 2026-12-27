// After tests/guest/gen_vectors.py of ps3recomp (https://github.com/sp00nznet/ps3recomp at e85647a), MIT, Copyright (c) 2026 Ned Heller / sp00nznet: LICENSE. The rules of
// the PowerPC Architecture, Book I, for the 64-bit mode of the Cell, and the operands that ps3recomp tries them with. Written over from Python to C++; the answers are its.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace ps3recomp_rules {

using u32 = uint32_t;
using u64 = uint64_t;
using s64 = int64_t;

inline constexpr u64 M64 = ~u64(0), M32 = 0xFFFFFFFFu, kTop = u64(1) << 63;

// ---- helpers
inline s64 sext(u64 v, int bits) { return s64(v << (64 - bits)) >> (64 - bits); }
inline s64 sext32(u64 v) { return sext(v, 32); }
inline u64 rotl64(u64 v, u32 n) { n &= 63; return n ? v << n | v >> (64 - n) : v; }
inline u64 rotl32dup(u64 v, u32 n) {                                    // rlw*: the low word turned, and the result in both halves
    const u64 lo = v & M32;
    n &= 31;
    const u64 r = n ? (lo << n | lo >> (32 - n)) & M32 : lo;
    return r << 32 | r;
}
inline u64 mask64(u32 mb, u32 me) {                                     // bit 0 is the highest; mb > me goes round
    const u64 from = M64 >> mb, to = me == 63 ? M64 : ~(M64 >> (me + 1));
    return mb <= me ? from & to : from | to;
}
inline u64 mask32(u32 mb, u32 me) { return mb <= me ? mask64(mb + 32, me + 32) : mask64(mb + 32, 63) | mask64(32, me + 32); }
inline u32 cr_signed(u64 v) { return s64(v) < 0 ? 8 : v ? 4 : 2; }
template <class T> u32 order(T a, T b) { return a < b ? 8 : a > b ? 4 : 2; }

// ---- integers. ca < 0: the instruction does not touch CA. !known: the architecture gives no result.
struct Result { u64 value = 0; int ca = -1; bool known = true; };
inline Result carry(u64 a, u64 b, u32 in) { const u64 s = a + b, t = s + in; return {t, s < a || t < s}; }

inline u64 high_signed(u64 a, u64 b) { return u64(u64((__int128)s64(a) * s64(b) >> 64)); }
inline u64 high_unsigned(u64 a, u64 b) { return u64((unsigned __int128)a * b >> 64); }
inline Result sra(u64 v, u32 n, int width) {
    const s64 s = sext(v, width);
    const u64 all = width == 64 ? M64 : M32, lost = n >= u32(width) ? v & all : n ? v & ((u64(1) << n) - 1) : 0;
    return {u64(n >= u32(width) ? (s < 0 ? -1 : 0) : s >> n), s < 0 && lost != 0};
}

struct RegisterRule { const char* name; bool carry_in; u64 mask; Result (*of)(u64 a, u64 b, u32 ca); };
inline constexpr RegisterRule kTwoRegisters[] = {
    {"add", false, M64, [](u64 a, u64 b, u32) { return Result{a + b}; }},
    {"subf", false, M64, [](u64 a, u64 b, u32) { return Result{b - a}; }},
    {"addc", false, M64, [](u64 a, u64 b, u32) { return carry(a, b, 0); }},
    {"subfc", false, M64, [](u64 a, u64 b, u32) { return carry(~a, b, 1); }},
    {"adde", true, M64, [](u64 a, u64 b, u32 ca) { return carry(a, b, ca); }},
    {"subfe", true, M64, [](u64 a, u64 b, u32 ca) { return carry(~a, b, ca); }},
    {"and", false, M64, [](u64 a, u64 b, u32) { return Result{a & b}; }},
    {"or", false, M64, [](u64 a, u64 b, u32) { return Result{a | b}; }},
    {"xor", false, M64, [](u64 a, u64 b, u32) { return Result{a ^ b}; }},
    {"nand", false, M64, [](u64 a, u64 b, u32) { return Result{~(a & b)}; }},
    {"nor", false, M64, [](u64 a, u64 b, u32) { return Result{~(a | b)}; }},
    {"eqv", false, M64, [](u64 a, u64 b, u32) { return Result{~(a ^ b)}; }},
    {"andc", false, M64, [](u64 a, u64 b, u32) { return Result{a & ~b}; }},
    {"orc", false, M64, [](u64 a, u64 b, u32) { return Result{a | ~b}; }},
    {"mullw", false, M64, [](u64 a, u64 b, u32) { return Result{u64(sext32(a) * sext32(b))}; }},
    {"mulhw", false, M32, [](u64 a, u64 b, u32) { return Result{u64(sext32(a) * sext32(b)) >> 32}; }},                       // the upper half is open
    {"mulhwu", false, M32, [](u64 a, u64 b, u32) { return Result{(a & M32) * (b & M32) >> 32}; }},
    {"mulld", false, M64, [](u64 a, u64 b, u32) { return Result{a * b}; }},
    {"mulhd", false, M64, [](u64 a, u64 b, u32) { return Result{high_signed(a, b)}; }},
    {"mulhdu", false, M64, [](u64 a, u64 b, u32) { return Result{high_unsigned(a, b)}; }},
    {"slw", false, M64, [](u64 a, u64 b, u32) { return Result{b & 32 ? 0 : (a & M32) << (b & 31) & M32}; }},
    {"srw", false, M64, [](u64 a, u64 b, u32) { return Result{b & 32 ? 0 : (a & M32) >> (b & 31)}; }},
    {"sld", false, M64, [](u64 a, u64 b, u32) { return Result{b & 64 ? 0 : a << (b & 63)}; }},
    {"srd", false, M64, [](u64 a, u64 b, u32) { return Result{b & 64 ? 0 : a >> (b & 63)}; }},
    {"sraw", false, M64, [](u64 a, u64 b, u32) { return sra(a, u32(b & 0x3F), 32); }},
    {"srad", false, M64, [](u64 a, u64 b, u32) { return sra(a, u32(b & 0x7F), 64); }},
    {"divw", false, M32, [](u64 a, u64 b, u32) {
        const s64 n = sext32(a), d = sext32(b);
        return d == 0 || (n == -0x80000000ll && d == -1) ? Result{0, -1, false} : Result{u64(n / d) & M32};
    }},
    {"divwu", false, M32, [](u64 a, u64 b, u32) { return b & M32 ? Result{(a & M32) / (b & M32)} : Result{0, -1, false}; }},
    {"divd", false, M64, [](u64 a, u64 b, u32) { return b == 0 || (a == kTop && b == M64) ? Result{0, -1, false} : Result{u64(s64(a) / s64(b))}; }},
    {"divdu", false, M64, [](u64 a, u64 b, u32) { return b ? Result{a / b} : Result{0, -1, false}; }},
};
inline constexpr RegisterRule kOneRegister[] = {
    {"neg", false, M64, [](u64 a, u64, u32) { return Result{0 - a}; }},
    {"addme", true, M64, [](u64 a, u64, u32 ca) { return carry(a, M64, ca); }},
    {"addze", true, M64, [](u64 a, u64, u32 ca) { return carry(a, 0, ca); }},
    {"subfme", true, M64, [](u64 a, u64, u32 ca) { return carry(~a, M64, ca); }},
    {"subfze", true, M64, [](u64 a, u64, u32 ca) { return carry(~a, 0, ca); }},
    {"extsb", false, M64, [](u64 a, u64, u32) { return Result{u64(sext(a, 8))}; }},
    {"extsh", false, M64, [](u64 a, u64, u32) { return Result{u64(sext(a, 16))}; }},
    {"extsw", false, M64, [](u64 a, u64, u32) { return Result{u64(sext32(a))}; }},
    {"cntlzw", false, M64, [](u64 a, u64, u32) { return Result{a & M32 ? u64(__builtin_clz(u32(a))) : 32}; }},
    {"cntlzd", false, M64, [](u64 a, u64, u32) { return Result{a ? u64(__builtin_clzll(a)) : 64}; }},
};
inline constexpr const char* kRecorded[] = {"add", "subf", "and", "or", "xor", "adde", "sraw"};              // tried with a dot too

struct BitRule { const char* name; u32 (*of)(u32 a, u32 b); };
inline constexpr BitRule kConditionBits[] = {
    {"crand", [](u32 a, u32 b) { return a & b; }}, {"cror", [](u32 a, u32 b) { return a | b; }}, {"crxor", [](u32 a, u32 b) { return a ^ b; }},
    {"crnand", [](u32 a, u32 b) { return 1 - (a & b); }}, {"crnor", [](u32 a, u32 b) { return 1 - (a | b); }}, {"creqv", [](u32 a, u32 b) { return 1 - (a ^ b); }},
    {"crandc", [](u32 a, u32 b) { return a & (1 - b); }}, {"crorc", [](u32 a, u32 b) { return a | (1 - b); }}};

// ---- doubles, by their bits. Python's floats are the host's doubles rounded to nearest, and so are these; what is a NaN is said by hand.
inline constexpr u64 kNaN = 0x7FF8000000000000ull, kInf = 0x7FF0000000000000ull;
inline u64 bits(double v) { u64 d; std::memcpy(&d, &v, sizeof d); return d; }
inline double number(u64 d) { double v; std::memcpy(&v, &d, sizeof v); return v; }
inline bool nan(u64 d) { return (d & ~kTop) > kInf; }
inline bool inf(u64 d) { return (d & ~kTop) == kInf; }
inline bool zero(u64 d) { return !(d & ~kTop); }
inline u64 quiet(u64 d) { return d | 0x0008000000000000ull; }
inline u64 fp_add(u64 a, u64 b) { return nan(a) ? quiet(a) : nan(b) ? quiet(b) : inf(a) && inf(b) && a != b ? kNaN : bits(number(a) + number(b)); }
inline u64 fp_sub(u64 a, u64 b) { return nan(a) ? quiet(a) : nan(b) ? quiet(b) : inf(a) && inf(b) && a == b ? kNaN : bits(number(a) - number(b)); }
inline u64 fp_mul(u64 a, u64 b) { return nan(a) ? quiet(a) : nan(b) ? quiet(b) : (inf(a) && zero(b)) || (zero(a) && inf(b)) ? kNaN : bits(number(a) * number(b)); }
inline u64 fp_div(u64 a, u64 b) { return nan(a) ? quiet(a) : nan(b) ? quiet(b) : (inf(a) && inf(b)) || (zero(a) && zero(b)) ? kNaN : bits(number(a) / number(b)); }
inline u64 fp_madd(u64 a, u64 c, u64 b) {                               // a * c + b, rounded once
    for (const u64 v : {a, c, b}) if (nan(v)) return quiet(v);
    const bool product_inf = inf(a) || inf(c);
    if ((inf(a) && zero(c)) || (zero(a) && inf(c)) || (product_inf && inf(b) && ((a ^ c ^ b) & kTop))) return kNaN;
    return bits(std::fma(number(a), number(c), number(b)));
}
inline u64 fp_frsp(u64 a) { return nan(a) ? quiet(a) : bits(double(float(number(a)))); }
inline u64 fp_fctiwz(u64 a) {
    if (nan(a)) return 0x80000000u;
    const double d = number(a);
    return d >= 2147483648.0 ? 0x7FFFFFFFu : d <= -2147483648.0 ? 0x80000000u : u64(s64(d)) & M32;
}
inline u64 fp_fsel(u64 a, u64 c, u64 b) { return !nan(a) && number(a) >= 0 ? c : b; }
inline u32 fp_fcmpu(u64 a, u64 b) { return nan(a) || nan(b) ? 1 : order(number(a), number(b)); }

struct FloatRule { const char* name; u64 (*of)(u64 a, u64 b); };
inline constexpr FloatRule kFloatPairs[] = {{"fadd", fp_add}, {"fsub", fp_sub}, {"fmul", fp_mul}, {"fdiv", fp_div}};

// ---- what they are tried with
inline constexpr u64 kCore[] = {0, 1, 0x7FFFFFFF, 0x80000000, kTop - 1, kTop, M64, 0xAAAA5555DEADBEEFull};
inline constexpr u64 kEdges[] = {0, 1, 2, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, kTop - 1, kTop, M64, 0x123456789ABCDEF0ull};
inline constexpr u64 kRecordPairs[][2] = {{0, 0}, {1, M64}, {M64, 1}, {kTop, 0}, {kTop - 1, 1}, {M64, M64}, {0x123456789ABCDEF0ull, 0xFEDCBA9876543210ull}};
inline constexpr int kSigned[] = {0, 1, -1, 0x7FFF, -0x8000, 0x1234}, kUnsigned[] = {0, 1, 0xFFFF, 0x8000, 0x1234};
inline constexpr u64 kWithImmediates[] = {0, 1, M64, 0x7FFFFFFF, 0x80000000, kTop, 0x123456789ABCDEF0ull};
inline constexpr u64 kRotated[] = {0x123456789ABCDEF0ull, M64, kTop, 0xFFFFFFFF, 0xF0F0F0F00F0F0F0Full, 1};
inline constexpr u32 kRlwinm[][3] = {{0, 0, 31}, {8, 0, 31}, {31, 0, 31}, {0, 24, 31}, {0, 0, 7}, {5, 5, 20}, {0, 30, 2}, {1, 31, 0}, {17, 12, 25}, {16, 16, 31}};
inline constexpr u32 kRlwimi[][3] = {{0, 8, 15}, {8, 0, 7}, {16, 16, 31}, {4, 28, 3}};
inline constexpr u32 kRldicl[][2] = {{0, 0}, {0, 32}, {32, 32}, {1, 63}, {63, 0}, {8, 56}, {40, 24}}, kRldicr[][2] = {{0, 63}, {0, 31}, {32, 31}, {1, 0}, {63, 62}, {16, 47}};
inline constexpr u32 kRldic[][2] = {{0, 0}, {8, 8}, {32, 16}, {1, 62}, {56, 4}}, kRldimi[][2] = {{0, 32}, {16, 16}, {32, 0}, {8, 40}};
inline constexpr u64 kCompared[][2] = {{0, 0}, {1, 2}, {2, 1}, {M64, 0}, {0, M64}, {kTop, kTop - 1}, {0x80000000, 0x7FFFFFFF}, {M64, M64}};
inline constexpr u64 kNaNA = kNaN | 1, kNaNB = kNaN | 2;                // two of them, to see which one comes out
inline constexpr double kFinite[] = {0.0, -0.0, 1.0, -1.0, 1.5, 2.0, 0.5, 3.0, 1e300, 1e-300, 0x1p-1074, 1.7976931348623157e308};
inline constexpr double kToSingle[] = {1.0, 1.5, 0.1, 1e300, -1e300, 1e-45, 0x1p-150, 3.4028235677973366e38};
inline constexpr double kToWord[] = {0.0, 0.9, -0.9, 1.5, -1.5, 2147483647.0, 2147483648.0, -2147483648.0, -2147483649.0, 1e300, -1e300};
inline constexpr u64 kFromDoubleword[] = {0, 1, M64, u64(1) << 62, (u64(1) << 53) + 1, kTop, kTop - 1, 0xFFFFFFFF00000000ull};

}  // namespace ps3recomp_rules
