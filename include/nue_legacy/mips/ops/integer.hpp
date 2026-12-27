// Whole numbers beyond one line of C++: multiplication and division with the results that each processor gives for a zero divisor and for the overflow case, and the 64-bit
// forms. Called by generated code and by the interpreter.
//
// No division of the family stops the program: a zero divisor has a result. Where the results come from:
//   R3000A, I/O processor, R5900   recorded on a PlayStation 2 (ps2autotests, cpu/iop/muldiv and cpu/ee/muldiv)
//   VR4300                         ares, ares/n64/cpu/interpreter-ipu.cpp (ISC), commit 620acad1; the 64-bit operands of mult and div too
//   Allegrex                       cpu_div of pspautotests as PPSSPP describes it: only divu by zero differs from the others
// `hi` and `lo` are registers of the context. A 32-bit result goes in with set32: on a 64-bit processor each half is sign extended, and the R5900's second pair (the upper halves) stays as it was.
#pragma once

#include "nue_legacy/mips/registers.hpp"

namespace nue::legacy::mips::ops::integer {

// ---- the exception of add, addi, sub and their 64-bit forms: the result does not fit in a signed number
inline bool add_overflows(uint32_t a, uint32_t b) { return (~(a ^ b) & (a ^ (a + b))) >> 31; }
inline bool add_overflows(uint64_t a, uint64_t b) { return (~(a ^ b) & (a ^ (a + b))) >> 63; }
inline bool sub_overflows(uint32_t a, uint32_t b) { return ((a ^ b) & (a ^ (a - b))) >> 31; }
inline bool sub_overflows(uint64_t a, uint64_t b) { return ((a ^ b) & (a ^ (a - b))) >> 63; }

// ---- 32 bits by 32 bits
template <class R> inline void set_product(R& hi, R& lo, uint64_t product) {
    set32(lo, uint32_t(product));
    set32(hi, uint32_t(product >> 32));
}
template <class R> inline void mult(R& hi, R& lo, uint32_t a, uint32_t b) { set_product(hi, lo, uint64_t(int64_t(int32_t(a)) * int64_t(int32_t(b)))); }
template <class R> inline void multu(R& hi, R& lo, uint32_t a, uint32_t b) { set_product(hi, lo, uint64_t(a) * b); }

template <class R> inline void div(R& hi, R& lo, uint32_t a, uint32_t b) {
    if (b == 0) {
        set32(lo, int32_t(a) < 0 ? 1u : 0xFFFFFFFFu);
        set32(hi, a);
    } else if (a == 0x80000000u && b == 0xFFFFFFFFu) {
        set32(lo, a);
        set32(hi, 0);
    } else {
        set32(lo, uint32_t(int32_t(a) / int32_t(b)));
        set32(hi, uint32_t(int32_t(a) % int32_t(b)));
    }
}
template <class R> inline void divu(R& hi, R& lo, uint32_t a, uint32_t b) {
    set32(lo, b ? a / b : 0xFFFFFFFFu);
    set32(hi, b ? a % b : a);
}
template <class R> inline void divu_allegrex(R& hi, R& lo, uint32_t a, uint32_t b) {
    set32(lo, b ? a / b : a <= 0xFFFFu ? 0xFFFFu : 0xFFFFFFFFu);
    set32(hi, b ? a % b : a);
}

// ---- the VR4300 looks at more than the low halves. For numbers that are sign extensions of 32-bit ones, as compilers keep them, these give the same as the functions above
template <class R> inline void mult_vr4300(R& hi, R& lo, uint64_t a, uint64_t b) { set_product(hi, lo, a * uint64_t(int64_t(b << 29) >> 29)); }        // 64 bits by 35
template <class R> inline void div_vr4300(R& hi, R& lo, uint64_t a, uint64_t b) {
    const int64_t dividend = int32_t(uint32_t(a)), divisor = int64_t(b);
    if (divisor == 0) {
        set32(lo, dividend < 0 ? 1u : 0xFFFFFFFFu);
        set32(hi, uint32_t(a));
    } else {                                                                                                          // the dividend has 32 bits: nothing overflows
        set32(lo, uint32_t(uint64_t(dividend / divisor)));
        set32(hi, uint32_t(uint64_t(dividend % divisor)));
    }
}

// ---- 64 bits by 64 bits (VR4300)
struct Product { uint64_t low, high; };
inline Product multiply(uint64_t a, uint64_t b) {
#if defined(__SIZEOF_INT128__)
    const unsigned __int128 p = static_cast<unsigned __int128>(a) * b;
    return {uint64_t(p), uint64_t(p >> 64)};
#else
    const uint64_t a0 = uint32_t(a), a1 = a >> 32, b0 = uint32_t(b), b1 = b >> 32;
    const uint64_t low = a0 * b0, middle = a1 * b0 + (low >> 32), other = a0 * b1 + uint32_t(middle);
    return {other << 32 | uint32_t(low), a1 * b1 + (middle >> 32) + (other >> 32)};
#endif
}
template <class R> inline void dmultu(R& hi, R& lo, uint64_t a, uint64_t b) {
    const Product p = multiply(a, b);
    set64(lo, p.low);
    set64(hi, p.high);
}
template <class R> inline void dmult(R& hi, R& lo, uint64_t a, uint64_t b) {
    const Product p = multiply(a, b);
    set64(lo, p.low);
    set64(hi, p.high - (int64_t(a) < 0 ? b : 0) - (int64_t(b) < 0 ? a : 0));
}
template <class R> inline void ddiv(R& hi, R& lo, uint64_t a, uint64_t b) {
    if (b == 0) {
        set64(lo, int64_t(a) < 0 ? 1 : ~uint64_t(0));
        set64(hi, a);
    } else if (a == uint64_t(1) << 63 && b == ~uint64_t(0)) {
        set64(lo, a);
        set64(hi, 0);
    } else {
        set64(lo, uint64_t(int64_t(a) / int64_t(b)));
        set64(hi, uint64_t(int64_t(a) % int64_t(b)));
    }
}
template <class R> inline void ddivu(R& hi, R& lo, uint64_t a, uint64_t b) {
    set64(lo, b ? a / b : ~uint64_t(0));
    set64(hi, b ? a % b : a);
}

}  // namespace nue::legacy::mips::ops::integer
