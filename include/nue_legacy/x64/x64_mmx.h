// MMX, on the registers of the x87 unit (x64_x87.h says what the bytes of X64Context::st mean). Written with src/legacy/x64/recomp/emit_mmx.cpp (package x64-emit-mmx); what is
// covered and where it differs from the processor: src/legacy/x64/recomp/notes/mmx.md. Included by x64_context.h, after x64_x87.h.
//
// A register is 64 bits, and nearly every instruction is one of SSE2 or SSSE3 on half the width: the helper of x64_sse_packed_integer.h does the work, and what is here
// brings two registers of 64 bits to it and takes 64 bits back. No function of simde's mmx.h is called, so the host's own MMX and x87 state is never touched.
#ifndef NUE_LEGACY_X64_MMX_H
#define NUE_LEGACY_X64_MMX_H

#include "x64_sse_packed.h"
#include "x64_sse_scalar.h"

// ---------------------------------------------------------------------------------------------------- registers
// What every instruction does to the unit, but for emms and the forms that touch no MMX register: all eight registers are in use, and the top of the stack is register 0.
X64_INLINE void x64_mm_state(X64Context& c) { c.ftop = 0; c.ftag = 0xFF; }
X64_INLINE uint64_t x64_mm(const X64Context& c, unsigned n) { return c.st[n].mm; }
X64_INLINE void x64_set_mm(X64Context& c, unsigned n, uint64_t v) {
    const uint64_t end = 0xFFFF;                       // sign and exponent all ones, which is a NaN or an infinity to the x87 unit; zeros after them
    c.st[n].mm = v;
    std::memcpy(c.st[n].b + 8, &end, 8);
    x64_mm_state(c);
}
X64_INLINE void x64_emms(X64Context& c) { c.ftop = 0; c.ftag = 0; }                                                              // what the registers hold stays in them

// ---------------------------------------------------------------------------------------------------- the instructions of SSE2 and SSSE3 on 64 bits
X64_INLINE V256 x64_mm_vector(uint64_t low, uint64_t high = 0) { V256 v{}; v.q[0] = low; v.q[1] = high; return v; }

using X64MmFunction = void(V256& d, const V256& s);
using X64MmShift = void(V256& d);

// Element by element: the lower half of what the 128-bit instruction makes of both.
template <X64MmFunction* op> X64_INLINE uint64_t x64_mm_each(uint64_t a, uint64_t b) { V256 d = x64_mm_vector(a); op(d, x64_mm_vector(b)); return d.q[0]; }
// punpckhbw and its kin interleave the upper halves of a and b: the upper half of what interleaving all of them gives (`op` is punpcklbw).
template <X64MmFunction* op> X64_INLINE uint64_t x64_mm_upper(uint64_t a, uint64_t b) { V256 d = x64_mm_vector(a); op(d, x64_mm_vector(b)); return d.q[1]; }
// Packs, and sums of neighbours: the results of a come before those of b, which is the order of one register that holds a and then b.
template <X64MmFunction* op> X64_INLINE uint64_t x64_mm_joined(uint64_t a, uint64_t b) { V256 d = x64_mm_vector(a, b); op(d, d); return d.q[0]; }
// pshufb takes three bits of each index and not four: with a in both halves the fourth does not matter.
template <X64MmFunction* op> X64_INLINE uint64_t x64_mm_twice(uint64_t a, uint64_t b) { V256 d = x64_mm_vector(a, a); op(d, x64_mm_vector(b)); return d.q[0]; }
template <X64MmShift* op> X64_INLINE uint64_t x64_mm_shift(uint64_t a) { V256 d = x64_mm_vector(a); op(d); return d.q[0]; }
// 8 bytes of a above b, from byte `imm` on; zeros above a.
template <uint8_t imm> X64_INLINE uint64_t x64_mm_palignr(uint64_t a, uint64_t b) { V256 d = x64_mm_vector(b, a); x64_psrldq<imm>(d); return d.q[0]; }

// One element of four; the immediate has two bits that count.
template <uint8_t imm> X64_INLINE uint32_t x64_mm_pextrw(uint64_t a) { return x64_pextrw<(imm & 3)>(x64_mm_vector(a)); }
template <uint8_t imm> X64_INLINE uint64_t x64_mm_pinsrw(uint64_t a, uint32_t v) { V256 d = x64_mm_vector(a); x64_pinsrw<(imm & 3)>(d, v); return d.q[0]; }
X64_INLINE uint32_t x64_mm_pmovmskb(uint64_t a) { return x64_pmovmskb(x64_mm_vector(a)); }

// The bytes of v whose top bit is set in the mask. The others are not touched, not even with the value they have: they may be another thread's.
inline void x64_maskmovq(uint64_t address, uint64_t v, uint64_t mask) {
    const uint32_t chosen = x64_mm_pmovmskb(mask);
    if (chosen == 0xFF) { x64_store_plain<uint64_t>(address, v); return; }
    for (unsigned i = 0; i < 8; ++i)
        if (chosen >> i & 1) x64_store_plain<uint8_t>(address + i, static_cast<uint8_t>(v >> 8 * i));
}

// ---------------------------------------------------------------------------------------------------- between MMX and vector registers
// Two integers of 32 bits and two floats or doubles. Rounding, and the answer for what does not fit, are those of the instructions of four and of two elements (x64_sse_packed_float.h).
X64_INLINE void x64_cvtpi2ps(V256& d, uint64_t s) { V256 t{}; x64_cvtdq2ps(t, x64_mm_vector(s)); x64_movsd(d, t); }              // the upper 8 bytes of d stay
X64_INLINE void x64_cvtpi2pd(V256& d, uint64_t s) { x64_cvtdq2pd(d, x64_mm_vector(s)); }
template <X64MmFunction* op> X64_INLINE uint64_t x64_mm_converted(const V256& s) { V256 t{}; op(t, s); return t.q[0]; }
X64_INLINE uint64_t x64_cvtps2pi(const V256& s) { return x64_mm_converted<x64_cvtps2dq>(s); }                                    // the lower two of four floats
X64_INLINE uint64_t x64_cvttps2pi(const V256& s) { return x64_mm_converted<x64_cvttps2dq>(s); }
X64_INLINE uint64_t x64_cvtpd2pi(const V256& s) { return x64_mm_converted<x64_cvtpd2dq>(s); }
X64_INLINE uint64_t x64_cvttpd2pi(const V256& s) { return x64_mm_converted<x64_cvttpd2dq>(s); }

#endif  // NUE_LEGACY_X64_MMX_H
