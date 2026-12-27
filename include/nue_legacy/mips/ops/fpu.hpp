// IEEE floating point of the Nintendo 64 (singles and doubles) and the PSP (singles). Called by generated code and by the interpreter.
//
//   put(ctx.f[4], add(ctx, ctx.f[2].f32, ctx.f[6].f32));                          add.s $f4, $f2, $f6
//   put(ctx.f[4], round_to<int32_t>(ctx, ctx.f[2].f64, ctx.fcr31 & 3));           cvt.w.d $f4, $f2
//   compare<14>(ctx, ctx.f[2].f32, ctx.f[6].f32);                                 c.le.s $f2, $f6
//
// The operations themselves are the host's, in the rounding mode that the guest chose (rounding.hpp). What the host does its own way is put right here, so that x64 and ARM64 give the same bits:
//
//   NaN          the Nintendo 64 leaves one bit pattern whatever came in; the PSP passes on the first NaN among the operands, made quiet, and makes a positive one of its own. A host's sign and choice differ
//   FS (bit 24)  a result that is not zero and too small for a normal number. The PSP: zero with its sign, but a small number to which zero is added stays. The Nintendo 64: zero, or the smallest normal
//                number when the mode rounds away from zero. Small means after rounding as if the exponent had no limit, so half of 0x00FFFFFF is small although the nearest number would be 0x00800000
//   conversions  to whole numbers out of range, and of a NaN: the nearest end of the range, and the upper end. The PSP does this. The Nintendo 64 stops the program with an exception that no setting avoids,
//                so any answer would do; this one is what the programs of its successors get
//   flags        invalid, division by zero, overflow and underflow are written to fcr31 (cause and flag) when a result shows them: a NaN, an infinity, something that FS cleared, a conversion out of range.
//                IDO's conversion to unsigned numbers looks at them. Inexact comes only together with overflow and underflow, an overflow that the mode rounds to the largest number is not noticed,
//                and the cause bits stay until the next result of this kind instead of the next operation
//
// No exception is raised, whatever the enable bits say. On the Nintendo 64 many operands end in the exception "unimplemented operation" (a small number, a quiet NaN of its own kind, a small result without FS): here
// the operation gives its IEEE result.
//
// Where the behaviour comes from: Nintendo 64: ares, ares/n64/cpu/interpreter-fpu.cpp (ISC, commit 620acad1), and n64-systemtest, src/tests/cop1 (MIT, commit 196f5421), which records the console. PSP: read from
// what hrydgard/pspautotests recorded on a console (tests/cpu/fpu, commit 59f23c04; no licence, nothing copied) and from the notes of PPSSPP (GPL-2.0-or-later, nothing copied).
#pragma once

#include "nue_legacy/mips/rounding.hpp"

#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace nue::legacy::mips::ops::fpu {

// ---------------------------------------------------------------------------------------------------- bits
template <class T> struct Format;
template <> struct Format<float> {
    using Bits = uint32_t;
    static constexpr Bits sign = 0x80000000u, infinity = 0x7F800000u, smallest = 0x00800000u, quiet = 0x00400000u;      // smallest: the smallest normal number
    static constexpr float scale = 0x1p64f, scaled_smallest = 0x1p-62f;                                              // enough to move any small number among the normal ones; `smallest` moved so
};
template <> struct Format<double> {
    using Bits = uint64_t;
    static constexpr Bits sign = 0x8000000000000000ull, infinity = 0x7FF0000000000000ull, smallest = 0x0010000000000000ull, quiet = 0x0008000000000000ull;
    static constexpr double scale = 0x1p512, scaled_smallest = 0x1p-510;
};
template <class T> using Bits = typename Format<T>::Bits;

template <class T> inline Bits<T> bits(T v) { Bits<T> b; std::memcpy(&b, &v, sizeof b); return b; }
template <class T> inline T number(Bits<T> b) { T v; std::memcpy(&v, &b, sizeof v); return v; }
template <class T> inline Bits<T> magnitude(T v) { return bits(v) & ~Format<T>::sign; }
template <class T> inline bool is_nan(T v) { return magnitude(v) > Format<T>::infinity; }
template <class T> inline bool is_finite(T v) { return magnitude(v) < Format<T>::infinity; }
template <class T> inline bool is_zero(T v) { return magnitude(v) == 0; }

// ---------------------------------------------------------------------------------------------------- the host's operations, in the mode it is in
// The pragma tells the compiler that the mode is not known: it neither works a result out by itself nor moves the operation over a change of the mode.
namespace host {
inline float add(float a, float b) {
#pragma STDC FENV_ACCESS ON
    return a + b;
}
inline double add(double a, double b) {
#pragma STDC FENV_ACCESS ON
    return a + b;
}
inline float subtract(float a, float b) {
#pragma STDC FENV_ACCESS ON
    return a - b;
}
inline double subtract(double a, double b) {
#pragma STDC FENV_ACCESS ON
    return a - b;
}
inline float multiply(float a, float b) {
#pragma STDC FENV_ACCESS ON
    return a * b;
}
inline double multiply(double a, double b) {
#pragma STDC FENV_ACCESS ON
    return a * b;
}
inline float divide(float a, float b) {
#pragma STDC FENV_ACCESS ON
    return a / b;
}
inline double divide(double a, double b) {
#pragma STDC FENV_ACCESS ON
    return a / b;
}
inline float root(float v) {
#pragma STDC FENV_ACCESS ON
    return __builtin_sqrtf(v);
}
inline double root(double v) {
#pragma STDC FENV_ACCESS ON
    return __builtin_sqrt(v);
}
inline float narrow(double v) {
#pragma STDC FENV_ACCESS ON
    return float(v);
}
inline float to_float(int32_t v) {
#pragma STDC FENV_ACCESS ON
    return float(v);
}
inline float to_float(int64_t v) {
#pragma STDC FENV_ACCESS ON
    return float(v);
}
inline double to_double(int64_t v) {
#pragma STDC FENV_ACCESS ON
    return double(v);
}
}  // namespace host

// ---------------------------------------------------------------------------------------------------- what differs between the two processors
template <class Context> struct Processor;
template <> struct Processor<Vr4300Context> { static constexpr uint32_t revision = 0x00000A00, writable = 0x0183FFFF; static constexpr bool directed_flush = true, passes_nan = false; };
template <> struct Processor<AllegrexContext> { static constexpr uint32_t revision = 0x00003351, writable = 0x0181FFFF; static constexpr bool directed_flush = false, passes_nan = true; };

// The NaN that an operation leaves whose operands were a and b.
template <class Context, class T> inline T nan_after(T a, T b) {
    using F = Format<T>;
    if constexpr (Processor<Context>::passes_nan) {
        if (is_nan(a)) return number<T>(bits(a) | F::quiet);
        if (is_nan(b)) return number<T>(bits(b) | F::quiet);
        return number<T>(F::infinity | F::quiet);
    } else {
        return number<T>(F::infinity | (F::quiet - 1));                          // 0x7FBFFFFF: for this processor the clear bit says quiet
    }
}

// The conditions as fcr31 has them, twice: causes from bit 12, flags from bit 2.
enum Exception : uint32_t { kInexact = 1, kUnderflow = 2, kOverflow = 4, kDivisionByZero = 8, kInvalid = 16 };
template <class Context> inline void raise(Context& ctx, uint32_t exceptions) { ctx.fcr31 = (ctx.fcr31 & ~(31u << 12)) | exceptions << 12 | exceptions << 2; }

// ---------------------------------------------------------------------------------------------------- results that want a second look
enum class Operation : uint8_t { sum, product, quotient, root };                                    // a difference is a sum: its operands are only asked whether they are zero

// A normal number and not the smallest one: what nearly all results are.
template <class T> inline bool is_ordinary(T v) { return magnitude(v) - (Format<T>::smallest + 1) < Format<T>::infinity - (Format<T>::smallest + 1); }

// Whether zero is the exact result, and not what became of something too small.
template <class T> inline bool zero_is_exact(Operation operation, T a, T b) {
    switch (operation) {
    case Operation::product: return is_zero(a) || is_zero(b);
    case Operation::quotient: return is_zero(a) || !is_finite(b);
    default: return true;
    }
}

// Whether the smallest normal number is the rounding of a result that was smaller: the operation again, with the result where the exponent has room.
template <class T> inline bool was_smaller(Operation operation, T a, T b) {
    using F = Format<T>;
    T again;
    switch (operation) {
    case Operation::product: again = magnitude(a) < magnitude(b) ? host::multiply(host::multiply(a, F::scale), b) : host::multiply(a, host::multiply(b, F::scale)); break;
    case Operation::quotient: again = host::divide(host::multiply(a, F::scale), b); break;
    default: return false;                                                                       // a sum down there is exact, and a root is never small
    }
    return magnitude(again) < bits(F::scaled_smallest);
}

// The result is not zero but too small for a normal number, and `r` is its rounding: what FS makes of it.
template <class Context, class T> inline T flushed(Context& ctx, T r) {
    using F = Format<T>;
    raise(ctx, kUnderflow | kInexact);
    const Bits<T> sign = bits(r) & F::sign;
    const bool away = Processor<Context>::directed_flush && (ctx.fcr31 & kFcr31Rounding) == (sign ? 3u : 2u);
    return number<T>(sign | (away ? F::smallest : 0));
}

// `r` is a NaN, an infinity, or not larger than the smallest normal number (and no exact zero).
template <class Context, class T> [[gnu::noinline, gnu::cold]] T look_again(Context& ctx, Operation operation, T a, T b, T r) {
    using F = Format<T>;
    if (is_nan(r)) {
        raise(ctx, kInvalid);
        return nan_after<Context>(a, b);
    }
    if (!is_finite(r)) {
        if (is_finite(a) && is_finite(b)) raise(ctx, operation == Operation::quotient && is_zero(b) ? uint32_t(kDivisionByZero) : uint32_t(kOverflow | kInexact));
        return r;
    }
    if (!(ctx.fcr31 & kFcr31Flush)) return r;
    if constexpr (!Processor<Context>::directed_flush) if (operation == Operation::sum && (is_zero(a) || is_zero(b))) return r;
    if (magnitude(r) == F::smallest && !was_smaller(operation, a, b)) return r;
    return flushed(ctx, r);
}
template <class Context, class T> inline T settled(Context& ctx, Operation operation, T a, T b, T r) {
    if (is_ordinary(r)) [[likely]] return r;
    if (is_zero(r) && zero_is_exact(operation, a, b)) return r;
    return look_again(ctx, operation, a, b, r);
}

// ---------------------------------------------------------------------------------------------------- arithmetic. T: float or double
template <class Context, class T> inline T add(Context& ctx, T a, T b) { return settled(ctx, Operation::sum, a, b, host::add(a, b)); }
template <class Context, class T> inline T subtract(Context& ctx, T a, T b) { return settled(ctx, Operation::sum, a, b, host::subtract(a, b)); }
template <class Context, class T> inline T multiply(Context& ctx, T a, T b) { return settled(ctx, Operation::product, a, b, host::multiply(a, b)); }
template <class Context, class T> inline T divide(Context& ctx, T a, T b) { return settled(ctx, Operation::quotient, a, b, host::divide(a, b)); }
template <class Context, class T> inline T root(Context& ctx, T v) { return settled(ctx, Operation::root, v, v, host::root(v)); }

// abs and neg. The Nintendo 64 calculates: a NaN becomes its own. The PSP changes the sign bit of whatever is there.
template <class Context, class T> inline T with_sign(Context& ctx, T v, Bits<T> b) {
    if constexpr (!Processor<Context>::passes_nan) if (is_nan(v)) [[unlikely]] { raise(ctx, kInvalid); return nan_after<Context>(v, v); }
    return number<T>(b);
}
template <class Context, class T> inline T absolute(Context& ctx, T v) { return with_sign(ctx, v, magnitude(v)); }
template <class Context, class T> inline T negative(Context& ctx, T v) { return with_sign(ctx, v, bits(v) ^ Format<T>::sign); }

// ---------------------------------------------------------------------------------------------------- between formats
template <class Context> [[gnu::noinline, gnu::cold]] float look_again(Context& ctx, double v, float r) {                  // cvt.s.d: the same questions
    if (is_nan(r)) { raise(ctx, kInvalid); return nan_after<Context>(r, r); }
    if (!is_finite(r)) { if (is_finite(v)) raise(ctx, kOverflow | kInexact); return r; }
    if (!(ctx.fcr31 & kFcr31Flush)) return r;
    if (magnitude(r) == Format<float>::smallest && magnitude(host::narrow(host::multiply(v, 0x1p64))) >= bits(Format<float>::scaled_smallest)) return r;
    return flushed(ctx, r);
}
template <class Context> inline float narrow(Context& ctx, double v) {                                                       // cvt.s.d
    const float r = host::narrow(v);
    if (is_ordinary(r)) [[likely]] return r;
    if (is_zero(v)) return r;
    return look_again(ctx, v, r);
}
template <class Context> inline double widen(Context& ctx, float v) {                                                        // cvt.d.s: exact
    if (is_nan(v)) [[unlikely]] { raise(ctx, kInvalid); return nan_after<Context>(double(0), double(0)); }
    return double(v);
}
inline float to_float(int32_t v) { return host::to_float(v); }                                                              // cvt.s.w, cvt.s.l: rounded in the guest's mode
inline float to_float(int64_t v) { return host::to_float(v); }
inline double to_double(int32_t v) { return double(v); }                                                                    // cvt.d.w: exact
inline double to_double(int64_t v) { return host::to_double(v); }                                                          // cvt.d.l

// ---------------------------------------------------------------------------------------------------- to whole numbers
// v without its fraction, rounded as `mode` says: 0 to the nearest, to the even one from the middle, 1 towards zero, 2 up, 3 down. Every step is exact, so the mode the host is in does not matter. -2^63 <= v < 2^63.
inline int64_t whole(double v, unsigned mode) {
    const int64_t n = int64_t(v);                                                                  // towards zero, always
    const double rest = v - double(n);
    switch (mode & 3) {
    case 0: {
        const double distance = rest < 0 ? -rest : rest;
        return distance > 0.5 || (distance == 0.5 && (n & 1)) ? (v < 0 ? n - 1 : n + 1) : n;
    }
    case 1: return n;
    case 2: return rest > 0 ? n + 1 : n;
    default: return rest < 0 ? n - 1 : n;
    }
}
// round, trunc, ceil, floor (modes 0 to 3) and cvt (the mode in fcr31), .w and .l
template <class Whole, class Context, class T> inline Whole round_to(Context& ctx, T value, unsigned mode) {
    constexpr int64_t low = std::numeric_limits<Whole>::min(), high = std::numeric_limits<Whole>::max();
    const double v = value;                                                                       // exact
    if (v >= -0x1p63 && v < 0x1p63) [[likely]] {
        const int64_t n = whole(v, mode);
        if (n >= low && n <= high) [[likely]] return Whole(n);
    }
    raise(ctx, kInvalid);
    return Whole(v < 0 ? low : high);
}
// The same with mode 1: what every (int) of a program is.
template <class Whole, class Context, class T> inline Whole truncate(Context& ctx, T v) {
    constexpr T low = T(std::numeric_limits<Whole>::min());                                        // a power of two, and so is the end that is left out
    if (v >= low && v < -low) [[likely]] return Whole(v);
    return round_to<Whole>(ctx, v, 1);
}

// ---------------------------------------------------------------------------------------------------- comparisons
// The four low bits of the instruction: 1 true when there is no order (one of them is a NaN), 2 true when equal, 4 true when less, 8 a NaN is an invalid operation. The result goes to bit 23 of fcr31.
template <class T> inline bool signals(T v) { return is_nan(v) && (bits(v) & Format<T>::quiet); }             // for these processors the bit means the opposite of what it means to the host
template <unsigned condition, class Context, class T> inline bool compared(Context& ctx, T a, T b) {
    if (__builtin_isunordered(a, b)) [[unlikely]] {
        if ((condition & 8) || signals(a) || signals(b)) raise(ctx, kInvalid);
        return (condition & 1) != 0;
    }
    return ((condition & 2) && a == b) || ((condition & 4) && a < b);
}
template <class Context> inline void set_condition(Context& ctx, bool value) { ctx.fcr31 = value ? ctx.fcr31 | kFcr31Condition : ctx.fcr31 & ~kFcr31Condition; }
template <unsigned condition, class Context, class T> inline void compare(Context& ctx, T a, T b) { set_condition(ctx, compared<condition>(ctx, a, b)); }

// PSP: a branch directly behind the comparison still sees the condition from before it (recorded on a console; compilers put an instruction between them). The old condition waits in two bits of the context's
// fcr31 that the register does not have, and only the branch behind the comparison looks at them: who jumps to that branch from elsewhere finds the condition where it always is.
inline constexpr uint32_t kOldCondition = 1u << 31, kOldConditionWaits = 1u << 30;
template <unsigned condition> inline void compare_before_branch(AllegrexContext& ctx, float a, float b) {
    const bool old = (ctx.fcr31 & kFcr31Condition) != 0;
    compare<condition>(ctx, a, b);
    ctx.fcr31 = (ctx.fcr31 & ~kOldCondition) | kOldConditionWaits | (old ? kOldCondition : 0);
}
inline bool condition_behind_compare(AllegrexContext& ctx) {
    const uint32_t fcr31 = ctx.fcr31;
    ctx.fcr31 = fcr31 & ~(kOldCondition | kOldConditionWaits);
    return (fcr31 & (fcr31 & kOldConditionWaits ? kOldCondition : kFcr31Condition)) != 0;
}

// ---------------------------------------------------------------------------------------------------- control registers
template <class Context> inline uint32_t control(const Context& ctx, unsigned number) {                                    // cfc1
    return number == 31 ? ctx.fcr31 & Processor<Context>::writable : number == 0 ? Processor<Context>::revision : 0;
}
template <class Context> inline void set_control(Context& ctx, uint32_t value) {                                            // ctc1 to register 31; the others cannot be written
    ctx.fcr31 = value & Processor<Context>::writable;
    guest_rounding_changed(ctx);
}

// ---------------------------------------------------------------------------------------------------- registers
// Nintendo 64: a result takes the whole register, also a single or a word: the upper half becomes zero.
inline void put(Fpr64& f, float v) { f.u64 = bits(v); }
inline void put(Fpr64& f, double v) { f.f64 = v; }
inline void put(Fpr64& f, int32_t v) { f.u64 = uint32_t(v); }
inline void put(Fpr64& f, int64_t v) { f.s64 = v; }
inline void put(Fpr32& f, float v) { f.f32 = v; }
inline void put(Fpr32& f, int32_t v) { f.s32 = v; }

// Nintendo 64, an odd number while FR is 0. An even one is always register n, and nobody asks. Of an odd one it depends on where the instruction names it:
//   destination of an operation, second operand (ft)     register n, whatever FR is
//   first operand (fs), dmfc1, dmtc1, ldc1, sdc1         the register before it: ctx.f[paired(ctx, n)]
//   mfc1, mtc1, lwc1, swc1                               the upper half of the register before it: word, set_word
inline unsigned paired(const Vr4300Context& ctx, unsigned odd) { return ctx.fr ? odd : odd - 1; }
inline uint32_t word(const Vr4300Context& ctx, unsigned odd) { return ctx.fr ? ctx.f[odd].u32 : uint32_t(ctx.f[odd - 1].u64 >> 32); }
inline void set_word(Vr4300Context& ctx, unsigned odd, uint32_t value) {
    if (ctx.fr) ctx.f[odd].u32 = value;
    else ctx.f[odd - 1].u64 = uint64_t(value) << 32 | ctx.f[odd - 1].u32;
}

}  // namespace nue::legacy::mips::ops::fpu
