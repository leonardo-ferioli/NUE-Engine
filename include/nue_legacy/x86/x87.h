// Helpers of generated code: the x87 unit on doubles: stack, precision and rounding control, compares, integer loads and stores, 80-bit loads and stores,
// transcendentals. The generated code calls these by name and never touches ctx.st itself, so that the model can change behind them.
//
// The model. A register is a `double`. Add, subtract, multiply, divide and square root round the significand to what the control word asks for: 24 bits (what
// Direct3D leaves on the Xbox) or 53, in its four directions, as the processor does while operands and results stay in a double's range. `fild qword` also keeps its
// 64 bits beside the value (X87Reg::i, a bit in ctx.fint), and they go with it through fxch, fld st(i), fst st(i), fcmovcc, fchs, fabs, frndint and 80-bit memory,
// so that a 64-bit integer that is only moved arrives as it was.
//
// Where it differs from the processor:
//   - 64-bit precision (control word 0x037F, after fninit) gives 53 bits.
//   - A register has a double's exponent: beyond 2^1024 it is infinity, below 2^-1022 it loses bits. The processor goes on to 2^16384.
//   - Arithmetic sees an integer beyond 2^53, a constant (pi has 64 bits) and an 80-bit value rounded to 53 bits.
//   - Of the exception flags the invalid operation, the division by zero and the stack fault are kept. Denormal, overflow, underflow and inexact never show, and
//     C1 never says that a result was rounded up. An unmasked exception is delivered by the next fwait and by nothing else.
//   - Instruction and data pointers of the environment are 0.
//
// The rounding field of the control word is not set on the host: _ftol changes it twice for every cast. Whoever rounds looks at the field. The rounding and the
// flush-to-zero of MXCSR are set on the host (x86_ldmxcsr), because SSE instructions are the host's own; the helpers here do not depend on them.
#pragma once
#include "nue_legacy/x86/memory.h"
#include "nue_legacy/x86/ops_arith.h"

#include <bit>
#include <limits>

#if defined(__x86_64__) || defined(_M_X64)
#include <emmintrin.h>
#endif

// 0 in x86_config.h leaves out the looks at full and empty registers, for a program that is known never to need them.
#ifndef X86_X87_CHECKS
#define X86_X87_CHECKS 1
#endif

namespace nue::legacy::x86 {

// Status word. ctx.fsw has all of it but TOP; X87_ES and X87_BUSY are kept in step with the flags and the masks.
enum : unsigned {
    X87_IE = 0x0001, X87_ZE = 0x0004, X87_EXCEPTIONS = 0x003F, X87_SF = 0x0040, X87_ES = 0x0080, X87_BUSY = 0x8000,
    X87_C0 = 0x0100, X87_C1 = 0x0200, X87_C2 = 0x0400, X87_C3 = 0x4000, X87_CC = X87_C0 | X87_C1 | X87_C2 | X87_C3,
};
enum X87Op : unsigned { X87_ADD, X87_MUL, X87_SUB, X87_SUBR, X87_DIV, X87_DIVR, X87_SQRT };     // as in D8 /digit; the R forms are source - destination, source / destination
struct X87Tbyte { uint64_t lo; uint16_t hi; };                                                       // ten bytes of memory: an 80-bit value or 18 decimal digits

// D9 E8 to EE, the 64 bits of the processor rounded once more, to nearest: x87_fld_constant.
inline constexpr double kX87L2T = 0x1.a934f0979a371p+1, kX87L2E = 0x1.71547652b82fep+0, kX87Pi = 0x1.921fb54442d18p+1, kX87Lg2 = 0x1.34413509f79ffp-2, kX87Ln2 = 0x1.62e42fefa39efp-1;

// ---- out of line (src/legacy/x86/runtime/x87*.cpp): faults, rare modes, and what is long

[[gnu::cold]] void x87_flag(X86Context& ctx, unsigned flags);                       // sticky flags of the status word
[[gnu::cold]] void x87_summary(X86Context& ctx);                                    // X87_ES and X87_BUSY again, after the masks changed
[[gnu::cold]] void x87_underflow(X86Context& ctx);                                  // an empty register was read
[[gnu::cold]] void x87_underflow_into(X86Context& ctx, unsigned n);                 // the same, and st[n] gets the default NaN
[[gnu::cold]] double x87_overflow(X86Context& ctx);                                 // a push onto a full register: what it pushes
[[gnu::cold]] double x87_nan(X86Context& ctx, double a, double b);                  // a result that is no number: that of the operands, or an invalid operation
[[gnu::cold]] double x87_divide_by_zero(X86Context& ctx, double a, double b);
[[gnu::cold]] double x87_quiet(X86Context& ctx, double v);                          // a NaN is loaded: a signalling one becomes quiet, and is an invalid operation
[[gnu::cold]] double x87_wide_nan(uint32_t bits);                                      // a float that is a NaN, still signalling if it was
[[gnu::cold]] void x87_copy_integer(X86Context& ctx, unsigned to, unsigned from);   // `i` and its bit after `d`, when ctx.fint says that there may be any
[[gnu::cold]] void x87_swap_integer(X86Context& ctx, unsigned a, unsigned b);
[[gnu::cold]] void x87_negate_integer(X86Context& ctx, unsigned n);
[[gnu::cold]] void x87_absolute_integer(X86Context& ctx, unsigned n);
[[gnu::cold]] void x87_fxch_empty(X86Context& ctx, unsigned a, unsigned b);
[[gnu::cold]] void x87_unmasked(X86Context& ctx, uint32_t address);                 // fwait with an exception that is not masked
double x87_exact(X86Context& ctx, X87Op op, double a, double b);                       // a op b in any precision and direction, right for every operand
double x87_round_integer(double v, unsigned direction);                                // to an integral value, whatever the host's rounding
float x87_round_float(double v, unsigned direction);                                   // to a float with its denormals, whatever the host's rounding and flushing

void x87_fld_f80(X86Context& ctx, uint64_t significand, uint16_t sign_exponent);
X87Tbyte x87_fst_f80(X86Context& ctx);
void x87_fbld(X86Context& ctx, uint64_t lo, uint16_t hi);
X87Tbyte x87_fbst(X86Context& ctx);
void x87_fscale(X86Context& ctx);
void x87_fxtract(X86Context& ctx);
void x87_fprem(X86Context& ctx);
void x87_fprem1(X86Context& ctx);
void x87_fxam(X86Context& ctx);
void x87_fninit(X86Context& ctx);
void x87_fnclex(X86Context& ctx);
void x87_fnstenv(X86Context& ctx, uint8_t* image, unsigned bytes);                    // 14 or 28 bytes, by the operand size
void x87_fldenv(X86Context& ctx, const uint8_t* image, unsigned bytes);
void x87_fnsave(X86Context& ctx, uint8_t* image, unsigned bytes);                     // 94 or 108
void x87_frstor(X86Context& ctx, const uint8_t* image, unsigned bytes);
inline constexpr unsigned kFxsaveBytes = 0x120;                                          // what fxsave writes and fxrstor reads of the 512 bytes
void x87_fxsave(const X86Context& ctx, uint8_t* image);
void x87_fxrstor(X86Context& ctx, const uint8_t* image);
void x87_fsin(X86Context& ctx);
void x87_fcos(X86Context& ctx);
void x87_fsincos(X86Context& ctx);
void x87_fptan(X86Context& ctx);
void x87_fpatan(X86Context& ctx);
void x87_f2xm1(X86Context& ctx);
void x87_fyl2x(X86Context& ctx);
void x87_fyl2xp1(X86Context& ctx);

// Rounding and flush-to-zero of an MXCSR value on the thread that calls. A thread begins with those of whoever made it: call this with ctx.mxcsr when a guest thread
// starts, and around guest code that runs in the middle of another thread's (an interrupt).
void x86_host_float(uint32_t mxcsr);
void x86_ldmxcsr(X86Context& ctx, uint32_t value);

// ---- the stack

X86_INLINE unsigned x87_index(const X86Context& ctx, unsigned i) { return (ctx.ftop + i) & 7; }
X86_INLINE double x87_get(const X86Context& ctx, unsigned i) { return ctx.st[x87_index(ctx, i)].d; }
X86_INLINE bool x87_empty(const X86Context& ctx, unsigned registers) { return X86_X87_CHECKS && (ctx.fempty & registers) != 0; }       // one bit for each, by physical number
X86_INLINE void x87_put(X86Context& ctx, unsigned n, double v) {                         // st[n], which is not empty
    ctx.st[n].d = v;
    if (ctx.fint) [[unlikely]] ctx.fint = uint8_t(ctx.fint & ~(1u << n));
}
X86_INLINE void x87_set(X86Context& ctx, unsigned i, double v) { x87_put(ctx, x87_index(ctx, i), v); }
X86_INLINE void x87_push(X86Context& ctx, double v) {
    const unsigned n = (ctx.ftop - 1u) & 7;
    if (X86_X87_CHECKS && !(ctx.fempty >> n & 1)) [[unlikely]] v = x87_overflow(ctx);
    ctx.ftop = uint8_t(n);
    ctx.fempty = uint8_t(ctx.fempty & ~(1u << n));
    ctx.fmmx = 0;
    x87_put(ctx, n, v);
}
X86_INLINE void x87_pop(X86Context& ctx) {
    ctx.fempty = uint8_t(ctx.fempty | 1u << ctx.ftop);
    ctx.ftop = uint8_t((ctx.ftop + 1) & 7);
}
X86_INLINE void x87_ffree(X86Context& ctx, unsigned i) { ctx.fempty = uint8_t(ctx.fempty | 1u << x87_index(ctx, i)); ctx.fmmx = 0; }
X86_INLINE void x87_fincstp(X86Context& ctx) { ctx.ftop = uint8_t((ctx.ftop + 1) & 7); ctx.fsw = uint16_t(ctx.fsw & ~X87_C1); }
X86_INLINE void x87_fdecstp(X86Context& ctx) { ctx.ftop = uint8_t((ctx.ftop - 1) & 7); ctx.fsw = uint16_t(ctx.fsw & ~X87_C1); }
X86_INLINE void x87_emms(X86Context& ctx) { ctx.ftop = 0; ctx.fempty = 0xFF; ctx.fmmx = 0; }      // an MMX instruction like the others: the stack begins at 0 again

// ---- moves

// A float as a double: exact. The host's conversion would make a signalling NaN quiet, and the operation it goes into has to see it.
X86_INLINE double x87_f32(float v) {
    if (v != v) [[unlikely]] return x87_wide_nan(std::bit_cast<uint32_t>(v));
#if defined(__aarch64__) || defined(_M_ARM64)
    // Flush-to-zero of this processor also takes denormal operands. The x87 never heard of it.
    const uint32_t bits = std::bit_cast<uint32_t>(v), fraction = bits & 0x7FFFFF;
    if (!(bits & 0x7F800000) && fraction) [[unlikely]] return (bits >> 31 ? -0x1p-149 : 0x1p-149) * fraction;
#endif
    return double(v);
}
X86_INLINE void x87_fld(X86Context& ctx, double v) {                                     // from memory
    if (v != v) [[unlikely]] v = x87_quiet(ctx, v);
    x87_push(ctx, v);
}
// fldpi and the other constants with more bits than a double has, in the direction of the rounding field. `above`: the exact number is above its nearest double.
X86_INLINE void x87_fld_constant(X86Context& ctx, double nearest, bool above) {
    const unsigned direction = ctx.fcw >> 10 & 3;
    if (direction) [[unlikely]] nearest = std::bit_cast<double>(std::bit_cast<uint64_t>(nearest) + uint64_t(direction == 2) - uint64_t(!above));
    x87_push(ctx, nearest);
}
X86_INLINE void x87_fild64(X86Context& ctx, int64_t v) {
    const bool room = !X86_X87_CHECKS || (ctx.fempty >> ((ctx.ftop - 1u) & 7) & 1);
    x87_push(ctx, double(v));
    if (!room) [[unlikely]] return;
    ctx.st[ctx.ftop].i = v;
    ctx.fint = uint8_t(ctx.fint | 1u << ctx.ftop);
}
X86_INLINE void x87_fld_st(X86Context& ctx, unsigned i) {
    const unsigned from = x87_index(ctx, i);
    double v = ctx.st[from].d;
    if (x87_empty(ctx, 1u << from)) [[unlikely]] {
        x87_underflow(ctx);
        v = std::bit_cast<double>(0xFFF8000000000000ull);
        ctx.fempty = uint8_t(ctx.fempty | 1u << ((ctx.ftop - 1u) & 7));                  // of two faults only the first is told: whether there is room does not matter any more
    }
    const unsigned integers = ctx.fint;
    x87_push(ctx, v);
    if (integers) [[unlikely]] x87_copy_integer(ctx, ctx.ftop, from);
}
X86_INLINE void x87_move(X86Context& ctx, unsigned to, unsigned from) {                  // physical numbers
    if (x87_empty(ctx, 1u << from)) [[unlikely]] return x87_underflow_into(ctx, to);
    ctx.st[to].d = ctx.st[from].d;
    ctx.fempty = uint8_t(ctx.fempty & ~(1u << to));
    if (ctx.fint) [[unlikely]] x87_copy_integer(ctx, to, from);
}
X86_INLINE void x87_fst_st(X86Context& ctx, unsigned i) { x87_move(ctx, x87_index(ctx, i), ctx.ftop); }
// fst st(0), and fstp st(0), the usual way to drop a value: only an empty register makes a difference.
X86_INLINE void x87_fst_st0(X86Context& ctx) { if (x87_empty(ctx, 1u << ctx.ftop)) [[unlikely]] x87_underflow_into(ctx, ctx.ftop); }
// D9 D8+i, in no manual: a move that raises nothing. From an empty register it does nothing. A pop comes after it.
X86_INLINE void x87_fstpnce(X86Context& ctx, unsigned i) { if (!x87_empty(ctx, 1u << ctx.ftop)) x87_move(ctx, x87_index(ctx, i), ctx.ftop); }
X86_INLINE void x87_fcmov(X86Context& ctx, unsigned i, bool condition) {
    const unsigned from = x87_index(ctx, i);
    if (x87_empty(ctx, 1u << ctx.ftop | 1u << from)) [[unlikely]] return x87_underflow_into(ctx, ctx.ftop);
    if (condition) x87_move(ctx, ctx.ftop, from);
}
X86_INLINE void x87_fxch(X86Context& ctx, unsigned i) {
    const unsigned a = ctx.ftop, b = x87_index(ctx, i);
    if (x87_empty(ctx, 1u << a | 1u << b)) [[unlikely]] return x87_fxch_empty(ctx, a, b);
    const double v = ctx.st[a].d;
    ctx.st[a].d = ctx.st[b].d;
    ctx.st[b].d = v;
    if (ctx.fint) [[unlikely]] x87_swap_integer(ctx, a, b);
}

// Stores of st0; the pop is an instruction of its own. The status word is as after the store, so a store to memory comes first and x87_pop after it.
X86_INLINE float x87_fst_f32(X86Context& ctx) {
    if (x87_empty(ctx, 1u << ctx.ftop)) [[unlikely]] { x87_underflow(ctx); return std::bit_cast<float>(0xFFC00000u); }
    const double v = ctx.st[ctx.ftop].d;
    if (((ctx.fcw & 0xC00u) | (ctx.mxcsr & 0xE000u)) == 0) [[likely]] return float(v);
    return x87_round_float(v, ctx.fcw >> 10 & 3);
}
X86_INLINE double x87_fst_f64(X86Context& ctx) {
    if (x87_empty(ctx, 1u << ctx.ftop)) [[unlikely]] { x87_underflow(ctx); return std::bit_cast<double>(0xFFF8000000000000ull); }
    return ctx.st[ctx.ftop].d;
}
X86_INLINE double x87_rint(const X86Context& ctx, double v) {                            // to an integral value, by the rounding field
    const unsigned direction = ctx.fcw >> 10 & 3;
    if (direction == 3) return __builtin_trunc(v);
    if (direction == 0 && !(ctx.mxcsr & 0x6000)) [[likely]] return __builtin_nearbyint(v);
    return x87_round_integer(v, direction);
}
template <class T> X86_INLINE T x87_fist(X86Context& ctx) {                               // T: int16_t, int32_t, int64_t
    constexpr T kIndefinite = std::numeric_limits<T>::min();                             // what does not fit, and a NaN
    constexpr double kLimit = -double(kIndefinite);
    const unsigned n = ctx.ftop;
    if (x87_empty(ctx, 1u << n)) [[unlikely]] { x87_underflow(ctx); return kIndefinite; }
    if (ctx.fint >> n & 1) [[unlikely]] {
        const int64_t i = ctx.st[n].i;
        if (int64_t(T(i)) == i) return T(i);
        x87_flag(ctx, X87_IE);
        return kIndefinite;
    }
    const double r = x87_rint(ctx, ctx.st[n].d);
    if (r >= -kLimit && r < kLimit) [[likely]] return T(int64_t(r));
    x87_flag(ctx, X87_IE);
    return kIndefinite;
}

// ---- arithmetic

inline constexpr uint64_t kX87Below24 = 0x1FFFFFFF;                                      // the bits of a double that a significand of 24 bits does not have
// To 24 bits, to nearest, by the significand alone: outside a float's range nothing becomes infinity or 0.
X86_INLINE double x87_round24(double v) {
    const uint64_t bits = std::bit_cast<uint64_t>(v);
    return std::bit_cast<double>((bits + (kX87Below24 >> 1) + (bits >> 29 & 1)) & ~kX87Below24);
}
// Rounds `r`, the 53-bit result of an operation on `operands` (the bits of both, ored). False: only x87_exact can say it, because of a direction that is not
// nearest, or because an operand has more than 24 bits and rounding twice could end elsewhere than rounding once.
X86_INLINE bool x87_round_result(const X86Context& ctx, double& r, uint64_t operands) {
    const uint32_t mode = (ctx.fcw & 0xF00u) | (ctx.mxcsr & 0x6000u);
    if (mode == 0) [[likely]] {
        if (operands & kX87Below24) [[unlikely]] return false;
        r = x87_round24(r);
        return true;
    }
    return (mode | 0x100) == 0x300;                                                       // 53 or 64 bits
}
template <X87Op Op> X86_INLINE double x87_compute(X86Context& ctx, double a, double b) {
    if constexpr (Op == X87_SUBR) return x87_compute<X87_SUB>(ctx, b, a);
    else if constexpr (Op == X87_DIVR) return x87_compute<X87_DIV>(ctx, b, a);
    else {
        double r;
        if constexpr (Op == X87_ADD) r = a + b;
        else if constexpr (Op == X87_SUB) r = a - b;
        else if constexpr (Op == X87_MUL) r = a * b;
        else {
            if (b == 0) [[unlikely]] return x87_divide_by_zero(ctx, a, b);
            r = a / b;
        }
        if (r != r) [[unlikely]] return x87_nan(ctx, a, b);
        if (x87_round_result(ctx, r, std::bit_cast<uint64_t>(a) | std::bit_cast<uint64_t>(b))) [[likely]] return r;
        return x87_exact(ctx, Op, a, b);
    }
}
template <X87Op Op> X86_INLINE void x87_op(X86Context& ctx, unsigned d, unsigned s) {    // st(d) = st(d) op st(s)
    const unsigned to = x87_index(ctx, d), from = x87_index(ctx, s);
    if (x87_empty(ctx, 1u << to | 1u << from)) [[unlikely]] return x87_underflow_into(ctx, to);
    x87_put(ctx, to, x87_compute<Op>(ctx, ctx.st[to].d, ctx.st[from].d));
}
template <X87Op Op> X86_INLINE void x87_op_value(X86Context& ctx, double v) {            // st0 = st0 op a value from memory
    const unsigned n = ctx.ftop;
    if (x87_empty(ctx, 1u << n)) [[unlikely]] return x87_underflow_into(ctx, n);
    x87_put(ctx, n, x87_compute<Op>(ctx, ctx.st[n].d, v));
}
X86_INLINE void x87_fsqrt(X86Context& ctx) {
    const unsigned n = ctx.ftop;
    if (x87_empty(ctx, 1u << n)) [[unlikely]] return x87_underflow_into(ctx, n);
    const double v = ctx.st[n].d;
    if (!(v >= 0)) [[unlikely]] return x87_put(ctx, n, x87_nan(ctx, v, v));
#if defined(__x86_64__) || defined(_M_X64)
    double r = _mm_cvtsd_f64(_mm_sqrt_sd(_mm_set_sd(v), _mm_set_sd(v)));                 // sqrt() of the C library also looks after errno
#else
    double r = __builtin_sqrt(v);
#endif
    if (!x87_round_result(ctx, r, std::bit_cast<uint64_t>(v))) [[unlikely]] r = x87_exact(ctx, X87_SQRT, v, v);
    x87_put(ctx, n, r);
}
X86_INLINE void x87_fchs(X86Context& ctx) {
    const unsigned n = ctx.ftop;
    if (x87_empty(ctx, 1u << n)) [[unlikely]] return x87_underflow_into(ctx, n);
    ctx.st[n].d = -ctx.st[n].d;
    if (ctx.fint) [[unlikely]] x87_negate_integer(ctx, n);
}
X86_INLINE void x87_fabs(X86Context& ctx) {
    const unsigned n = ctx.ftop;
    if (x87_empty(ctx, 1u << n)) [[unlikely]] return x87_underflow_into(ctx, n);
    ctx.st[n].d = __builtin_fabs(ctx.st[n].d);
    if (ctx.fint) [[unlikely]] x87_absolute_integer(ctx, n);
}
X86_INLINE void x87_frndint(X86Context& ctx) {
    const unsigned n = ctx.ftop;
    if (x87_empty(ctx, 1u << n)) [[unlikely]] return x87_underflow_into(ctx, n);
    if (ctx.fint >> n & 1) [[unlikely]] return;
    ctx.st[n].d = x87_rint(ctx, ctx.st[n].d);
}

// ---- compares. C3 C2 C0 are 000 when st0 is greater, 001 when it is less, 100 when equal, 111 when one of the two is a NaN; C1 is 0

X86_INLINE unsigned x87_compare(double a, double b) {
    return unsigned(!(a >= b)) << 8 | unsigned(__builtin_isunordered(a, b)) << 10 | unsigned(!__builtin_islessgreater(a, b)) << 14;
}
// fucom (Quiet) lets a quiet NaN pass; fcom calls it an invalid operation. `registers`: those that must not be empty.
template <bool Quiet> X86_INLINE unsigned x87_compare_with(X86Context& ctx, double b, unsigned registers) {
    if (x87_empty(ctx, registers)) [[unlikely]] { x87_underflow(ctx); return X87_C0 | X87_C2 | X87_C3; }
    const double a = ctx.st[ctx.ftop].d;
    if (!Quiet && __builtin_isunordered(a, b)) [[unlikely]] x87_flag(ctx, X87_IE);
    return x87_compare(a, b);
}
X86_INLINE void x87_set_cc(X86Context& ctx, unsigned cc) { ctx.fsw = uint16_t((ctx.fsw & ~X87_CC) | cc); }
X86_INLINE void x87_fcom(X86Context& ctx, double b) { x87_set_cc(ctx, x87_compare_with<false>(ctx, b, 1u << ctx.ftop)); }              // with memory; ftst: with 0
X86_INLINE void x87_fcom_st(X86Context& ctx, unsigned i) { x87_set_cc(ctx, x87_compare_with<false>(ctx, x87_get(ctx, i), 1u << ctx.ftop | 1u << x87_index(ctx, i))); }
X86_INLINE void x87_fucom_st(X86Context& ctx, unsigned i) { x87_set_cc(ctx, x87_compare_with<true>(ctx, x87_get(ctx, i), 1u << ctx.ftop | 1u << x87_index(ctx, i))); }
// Into ZF PF CF, in the places of C3 C2 C0. OF SF AF become 0.
template <uint32_t N, bool Quiet> X86_INLINE void x87_fcomi(X86Context& ctx, X86Flags& f, unsigned i) {
    const unsigned cc = x87_compare_with<Quiet>(ctx, x87_get(ctx, i), 1u << ctx.ftop | 1u << x87_index(ctx, i));
    ctx.fsw = uint16_t(ctx.fsw & ~X87_C1);
    if constexpr (N & X86_CF) f.cf = cc >> 8 & 1;
    if constexpr (N & X86_PF) f.pf = cc >> 10 & 1;
    if constexpr (N & X86_ZF) f.zf = cc >> 14 & 1;
    if constexpr (N & X86_AF) f.af = 0;
    if constexpr (N & X86_SF) f.sf = 0;
    if constexpr (N & X86_OF) f.of = 0;
}

// ---- control

X86_INLINE uint16_t x87_fnstsw(const X86Context& ctx) { return uint16_t(ctx.fsw | ctx.ftop << 11); }
X86_INLINE void x87_fldcw(X86Context& ctx, uint16_t v) {
    ctx.fcw = uint16_t((v & 0x1F3F) | 0x0040);                                            // as it reads back
    if (ctx.fsw & X87_EXCEPTIONS) [[unlikely]] x87_summary(ctx);
}
X86_INLINE void x87_fwait(X86Context& ctx, uint32_t address) { if (ctx.fsw & X87_ES) [[unlikely]] x87_unmasked(ctx, address); }

// Images go through a buffer, two bytes at a time, because the guest's address may be any.
X86_INLINE uint16_t x87_word(const uint8_t* image, uint32_t at) { uint16_t v; std::memcpy(&v, image + at, 2); return v; }
X86_INLINE void x87_set_word(uint8_t* image, uint32_t at, uint16_t v) { std::memcpy(image + at, &v, 2); }

}  // namespace nue::legacy::x86
