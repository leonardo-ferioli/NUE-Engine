// Every instruction of MMX and SSE that computes something, once: how it is written in machine code, and the helper that does it. Three programs read the list:
// make_guest.cpp writes a function for each form, run.cpp calls them recompiled, and processor.cpp runs the same bytes on the processor of the machine.
//
//   X(where the result is, forms, name, the helper, last byte, opcode ...)
//
// The first operand is register 0, the second register 1 or memory at ecx. In the helper `d` and `s` are the two as X86Xmm, `a` and `b` their lower halves, which is
// what the mm registers hold; ecx is the lowest 32 bits of s. The last byte is the immediate, or a nop.
#pragma once
#include "nue_legacy/x86/sse.h"

#include <vector>

namespace simd_test {
using namespace nue::legacy::x86;

enum Result { Mm, Xmm, Eax };
enum Forms { Both, Register, Memory };                       // of the second operand

#define SIMD_MMX_INSTRUCTIONS(X) \
    X(Mm, Both, paddb, mmx_paddb(a, b), 0x90, 0x0F, 0xFC) \
    X(Mm, Both, paddw, mmx_paddw(a, b), 0x90, 0x0F, 0xFD) \
    X(Mm, Both, paddd, mmx_paddd(a, b), 0x90, 0x0F, 0xFE) \
    X(Mm, Both, paddsb, mmx_paddsb(a, b), 0x90, 0x0F, 0xEC) \
    X(Mm, Both, paddsw, mmx_paddsw(a, b), 0x90, 0x0F, 0xED) \
    X(Mm, Both, paddusb, mmx_paddusb(a, b), 0x90, 0x0F, 0xDC) \
    X(Mm, Both, paddusw, mmx_paddusw(a, b), 0x90, 0x0F, 0xDD) \
    X(Mm, Both, psubb, mmx_psubb(a, b), 0x90, 0x0F, 0xF8) \
    X(Mm, Both, psubw, mmx_psubw(a, b), 0x90, 0x0F, 0xF9) \
    X(Mm, Both, psubd, mmx_psubd(a, b), 0x90, 0x0F, 0xFA) \
    X(Mm, Both, psubsb, mmx_psubsb(a, b), 0x90, 0x0F, 0xE8) \
    X(Mm, Both, psubsw, mmx_psubsw(a, b), 0x90, 0x0F, 0xE9) \
    X(Mm, Both, psubusb, mmx_psubusb(a, b), 0x90, 0x0F, 0xD8) \
    X(Mm, Both, psubusw, mmx_psubusw(a, b), 0x90, 0x0F, 0xD9) \
    X(Mm, Both, pmullw, mmx_pmullw(a, b), 0x90, 0x0F, 0xD5) \
    X(Mm, Both, pmulhw, mmx_pmulhw(a, b), 0x90, 0x0F, 0xE5) \
    X(Mm, Both, pmulhuw, mmx_pmulhuw(a, b), 0x90, 0x0F, 0xE4) \
    X(Mm, Both, pmaddwd, mmx_pmaddwd(a, b), 0x90, 0x0F, 0xF5) \
    X(Mm, Both, pcmpeqb, mmx_pcmpeqb(a, b), 0x90, 0x0F, 0x74) \
    X(Mm, Both, pcmpeqw, mmx_pcmpeqw(a, b), 0x90, 0x0F, 0x75) \
    X(Mm, Both, pcmpeqd, mmx_pcmpeqd(a, b), 0x90, 0x0F, 0x76) \
    X(Mm, Both, pcmpgtb, mmx_pcmpgtb(a, b), 0x90, 0x0F, 0x64) \
    X(Mm, Both, pcmpgtw, mmx_pcmpgtw(a, b), 0x90, 0x0F, 0x65) \
    X(Mm, Both, pcmpgtd, mmx_pcmpgtd(a, b), 0x90, 0x0F, 0x66) \
    X(Mm, Both, pand, mmx_pand(a, b), 0x90, 0x0F, 0xDB) \
    X(Mm, Both, pandn, mmx_pandn(a, b), 0x90, 0x0F, 0xDF) \
    X(Mm, Both, por, mmx_por(a, b), 0x90, 0x0F, 0xEB) \
    X(Mm, Both, pxor, mmx_pxor(a, b), 0x90, 0x0F, 0xEF) \
    X(Mm, Both, psllw, mmx_psllw(a, b), 0x90, 0x0F, 0xF1) \
    X(Mm, Both, pslld, mmx_pslld(a, b), 0x90, 0x0F, 0xF2) \
    X(Mm, Both, psllq, mmx_psllq(a, b), 0x90, 0x0F, 0xF3) \
    X(Mm, Both, psrlw, mmx_psrlw(a, b), 0x90, 0x0F, 0xD1) \
    X(Mm, Both, psrld, mmx_psrld(a, b), 0x90, 0x0F, 0xD2) \
    X(Mm, Both, psrlq, mmx_psrlq(a, b), 0x90, 0x0F, 0xD3) \
    X(Mm, Both, psraw, mmx_psraw(a, b), 0x90, 0x0F, 0xE1) \
    X(Mm, Both, psrad, mmx_psrad(a, b), 0x90, 0x0F, 0xE2) \
    X(Mm, Both, packsswb, mmx_packsswb(a, b), 0x90, 0x0F, 0x63) \
    X(Mm, Both, packssdw, mmx_packssdw(a, b), 0x90, 0x0F, 0x6B) \
    X(Mm, Both, packuswb, mmx_packuswb(a, b), 0x90, 0x0F, 0x67) \
    X(Mm, Both, punpcklbw, mmx_punpcklbw(a, b), 0x90, 0x0F, 0x60) \
    X(Mm, Both, punpcklwd, mmx_punpcklwd(a, b), 0x90, 0x0F, 0x61) \
    X(Mm, Both, punpckldq, mmx_punpckldq(a, b), 0x90, 0x0F, 0x62) \
    X(Mm, Both, punpckhbw, mmx_punpckhbw(a, b), 0x90, 0x0F, 0x68) \
    X(Mm, Both, punpckhwd, mmx_punpckhwd(a, b), 0x90, 0x0F, 0x69) \
    X(Mm, Both, punpckhdq, mmx_punpckhdq(a, b), 0x90, 0x0F, 0x6A) \
    X(Mm, Both, pavgb, mmx_pavgb(a, b), 0x90, 0x0F, 0xE0) \
    X(Mm, Both, pavgw, mmx_pavgw(a, b), 0x90, 0x0F, 0xE3) \
    X(Mm, Both, psadbw, mmx_psadbw(a, b), 0x90, 0x0F, 0xF6) \
    X(Mm, Both, pminub, mmx_pminub(a, b), 0x90, 0x0F, 0xDA) \
    X(Mm, Both, pmaxub, mmx_pmaxub(a, b), 0x90, 0x0F, 0xDE) \
    X(Mm, Both, pminsw, mmx_pminsw(a, b), 0x90, 0x0F, 0xEA) \
    X(Mm, Both, pmaxsw, mmx_pmaxsw(a, b), 0x90, 0x0F, 0xEE) \
    X(Mm, Both, pshufw_1B, mmx_pshufw<0x1B>(b), 0x1B, 0x0F, 0x70) \
    X(Mm, Both, pshufw_00, mmx_pshufw<0x00>(b), 0x00, 0x0F, 0x70) \
    X(Mm, Both, pshufw_9C, mmx_pshufw<0x9C>(b), 0x9C, 0x0F, 0x70) \
    X(Mm, Both, pinsrw_0, mmx_pinsrw<0>(a, s.u[0]), 0x00, 0x0F, 0xC4) \
    X(Mm, Both, pinsrw_2, mmx_pinsrw<2>(a, s.u[0]), 0x02, 0x0F, 0xC4) \
    X(Mm, Both, pinsrw_7, mmx_pinsrw<7>(a, s.u[0]), 0x07, 0x0F, 0xC4) \
    X(Mm, Both, movd, uint64_t(s.u[0]), 0x90, 0x0F, 0x6E) \
    X(Mm, Both, movq, uint64_t(b), 0x90, 0x0F, 0x6F) \
    X(Eax, Register, pextrw_1, mmx_pextrw<1>(b), 0x01, 0x0F, 0xC5) \
    X(Eax, Register, pextrw_3, mmx_pextrw<3>(b), 0x03, 0x0F, 0xC5) \
    X(Eax, Register, pmovmskb, mmx_pmovmskb(b), 0x90, 0x0F, 0xD7)

#define SIMD_SSE_INSTRUCTIONS(X) \
    X(Xmm, Both, addps, sse_addps(d, s), 0x90, 0x0F, 0x58) \
    X(Xmm, Both, subps, sse_subps(d, s), 0x90, 0x0F, 0x5C) \
    X(Xmm, Both, mulps, sse_mulps(d, s), 0x90, 0x0F, 0x59) \
    X(Xmm, Both, divps, sse_divps(d, s), 0x90, 0x0F, 0x5E) \
    X(Xmm, Both, minps, sse_minps(d, s), 0x90, 0x0F, 0x5D) \
    X(Xmm, Both, maxps, sse_maxps(d, s), 0x90, 0x0F, 0x5F) \
    X(Xmm, Both, sqrtps, sse_sqrtps(s), 0x90, 0x0F, 0x51) \
    X(Xmm, Both, andps, sse_andps(d, s), 0x90, 0x0F, 0x54) \
    X(Xmm, Both, andnps, sse_andnps(d, s), 0x90, 0x0F, 0x55) \
    X(Xmm, Both, orps, sse_orps(d, s), 0x90, 0x0F, 0x56) \
    X(Xmm, Both, xorps, sse_xorps(d, s), 0x90, 0x0F, 0x57) \
    X(Xmm, Both, addss, sse_addss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x58) \
    X(Xmm, Both, subss, sse_subss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x5C) \
    X(Xmm, Both, mulss, sse_mulss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x59) \
    X(Xmm, Both, divss, sse_divss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x5E) \
    X(Xmm, Both, minss, sse_minss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x5D) \
    X(Xmm, Both, maxss, sse_maxss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x5F) \
    X(Xmm, Both, sqrtss, sse_sqrtss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x51) \
    X(Xmm, Both, cmpps_eq, sse_cmpps<0>(d, s), 0x00, 0x0F, 0xC2) \
    X(Xmm, Both, cmpps_lt, sse_cmpps<1>(d, s), 0x01, 0x0F, 0xC2) \
    X(Xmm, Both, cmpps_le, sse_cmpps<2>(d, s), 0x02, 0x0F, 0xC2) \
    X(Xmm, Both, cmpps_unord, sse_cmpps<3>(d, s), 0x03, 0x0F, 0xC2) \
    X(Xmm, Both, cmpps_neq, sse_cmpps<4>(d, s), 0x04, 0x0F, 0xC2) \
    X(Xmm, Both, cmpps_nlt, sse_cmpps<5>(d, s), 0x05, 0x0F, 0xC2) \
    X(Xmm, Both, cmpps_nle, sse_cmpps<6>(d, s), 0x06, 0x0F, 0xC2) \
    X(Xmm, Both, cmpps_ord, sse_cmpps<7>(d, s), 0x07, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_eq, sse_cmpss<0>(d, s.f[0]), 0x00, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_lt, sse_cmpss<1>(d, s.f[0]), 0x01, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_le, sse_cmpss<2>(d, s.f[0]), 0x02, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_unord, sse_cmpss<3>(d, s.f[0]), 0x03, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_neq, sse_cmpss<4>(d, s.f[0]), 0x04, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_nlt, sse_cmpss<5>(d, s.f[0]), 0x05, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_nle, sse_cmpss<6>(d, s.f[0]), 0x06, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, cmpss_ord, sse_cmpss<7>(d, s.f[0]), 0x07, 0xF3, 0x0F, 0xC2) \
    X(Xmm, Both, shufps_1B, sse_shufps<0x1B>(d, s), 0x1B, 0x0F, 0xC6) \
    X(Xmm, Both, shufps_88, sse_shufps<0x88>(d, s), 0x88, 0x0F, 0xC6) \
    X(Xmm, Both, shufps_72, sse_shufps<0x72>(d, s), 0x72, 0x0F, 0xC6) \
    X(Xmm, Both, unpcklps, sse_unpcklps(d, s), 0x90, 0x0F, 0x14) \
    X(Xmm, Both, unpckhps, sse_unpckhps(d, s), 0x90, 0x0F, 0x15) \
    X(Xmm, Both, movaps, s, 0x90, 0x0F, 0x28) \
    X(Xmm, Both, movups, s, 0x90, 0x0F, 0x10) \
    X(Xmm, Register, movss_register, sse_scalar_bits(d, s.u[0]), 0x90, 0xF3, 0x0F, 0x10) \
    X(Xmm, Memory, movss_memory, sse_load_scalar(s.u[0]), 0x90, 0xF3, 0x0F, 0x10) \
    X(Xmm, Register, movhlps, sse_low(d, s.q[1]), 0x90, 0x0F, 0x12) \
    X(Xmm, Memory, movlps, sse_low(d, s.q[0]), 0x90, 0x0F, 0x12) \
    X(Xmm, Register, movlhps, sse_high(d, s.q[0]), 0x90, 0x0F, 0x16) \
    X(Xmm, Memory, movhps, sse_high(d, s.q[0]), 0x90, 0x0F, 0x16) \
    X(Eax, Register, movmskps, sse_movmskps(s), 0x90, 0x0F, 0x50) \
    X(Xmm, Both, cvtsi2ss, sse_cvtsi2ss(d, s.u[0]), 0x90, 0xF3, 0x0F, 0x2A) \
    X(Xmm, Both, cvtpi2ps, sse_cvtpi2ps(d, b), 0x90, 0x0F, 0x2A) \
    X(Eax, Both, cvtss2si, sse_cvtss2si(s.f[0]), 0x90, 0xF3, 0x0F, 0x2D) \
    X(Eax, Both, cvttss2si, sse_cvttss2si(s.f[0]), 0x90, 0xF3, 0x0F, 0x2C) \
    X(Mm, Both, cvtps2pi, sse_cvtps2pi(b), 0x90, 0x0F, 0x2D) \
    X(Mm, Both, cvttps2pi, sse_cvttps2pi(b), 0x90, 0x0F, 0x2C)

// Their bits are not those of the machine's own.
#define SIMD_ESTIMATES(X) \
    X(Xmm, Both, rcpps, sse_rcpps(s), 0x90, 0x0F, 0x53) \
    X(Xmm, Both, rsqrtps, sse_rsqrtps(s), 0x90, 0x0F, 0x52) \
    X(Xmm, Both, rcpss, sse_rcpss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x53) \
    X(Xmm, Both, rsqrtss, sse_rsqrtss(d, s.f[0]), 0x90, 0xF3, 0x0F, 0x52)

// d with the result in it, where the wrappers of all three programs leave it.
inline X86Xmm put(X86Xmm d, uint64_t v) { d.q[0] = v; return d; }
inline X86Xmm put(X86Xmm d, uint32_t v) { d.u[0] = v; return d; }
inline X86Xmm put(X86Xmm, X86Xmm v) { return v; }

#define SIMD_HELPER(expression) \
    [](const X86Xmm& d, const X86Xmm& s) { \
        [[maybe_unused]] const uint64_t a = d.q[0], b = s.q[0]; \
        return put(d, expression); \
    }

struct Instruction {
    const char* name;
    Result result;
    Forms forms;
    X86Xmm (*helper)(const X86Xmm& d, const X86Xmm& s);
    int last;
    std::vector<int> opcode;
    bool integers;                                           // d and s are lanes of integers
};
inline const std::vector<Instruction>& instructions() {
#define SIMD_MMX_ROW(result, forms, name, expression, last, ...) {#name, result, forms, SIMD_HELPER(expression), last, {__VA_ARGS__}, true},
#define SIMD_SSE_ROW(result, forms, name, expression, last, ...) {#name, result, forms, SIMD_HELPER(expression), last, {__VA_ARGS__}, false},
    static const std::vector<Instruction> all = {SIMD_MMX_INSTRUCTIONS(SIMD_MMX_ROW) SIMD_SSE_INSTRUCTIONS(SIMD_SSE_ROW) SIMD_ESTIMATES(SIMD_SSE_ROW)};
    return all;
}

// The shifts by an immediate: 0F opcode, with a digit in the place of the second register.
struct Shift { const char* name; int opcode, digit; uint64_t (*helper)(uint64_t, uint64_t); };
inline constexpr Shift kShifts[] = {
    {"psrlw", 0x71, 2, mmx_psrlw}, {"psraw", 0x71, 4, mmx_psraw}, {"psllw", 0x71, 6, mmx_psllw}, {"psrld", 0x72, 2, mmx_psrld}, {"psrad", 0x72, 4, mmx_psrad}, {"pslld", 0x72, 6, mmx_pslld},
    {"psrlq", 0x73, 2, mmx_psrlq}, {"psllq", 0x73, 6, mmx_psllq},
};
inline constexpr int kCounts[] = {0, 1, 7, 16, 31, 33, 200};

}  // namespace simd_test
