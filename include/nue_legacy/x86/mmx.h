// Helpers of generated code: MMX and the instructions SSE added to it.
//
// A value is the uint64_t of an mm register, lane 0 in its low bits, and a helper gives the new destination: d op s. The lanes are clang's vectors, here and in sse.h,
// and nothing else: one text for every host, which the compiler turns into the instruction itself on x86-64 (paddsw, on an xmm register) and into its like on arm64.
// simde, which the Xbox 360 module uses, is left out on purpose. Its mmx.h runs the host's own MMX instructions, which take the x87 unit of the host with them and
// want an emms; its estimates of 1/x are the host's; and its headers would be read again for each file of a game.
//
// Every one of these instructions leaves the x87 unit with its stack pointer at 0 and no register empty: mmx_use() stands behind each. emms is x87_emms (x87.h).
// mm0 is the physical register 0 (X87Reg::mm).
#pragma once
#include "nue_legacy/x86/memory.h"
#include "nue_legacy/x86/ops_arith.h"

#include <bit>

namespace nue::legacy::x86 {

typedef uint8_t X86u8x8 __attribute__((vector_size(8)));
typedef int8_t X86s8x8 __attribute__((vector_size(8)));
typedef uint16_t X86u16x4 __attribute__((vector_size(8)));
typedef int16_t X86s16x4 __attribute__((vector_size(8)));
typedef uint32_t X86u32x2 __attribute__((vector_size(8)));
typedef int32_t X86s32x2 __attribute__((vector_size(8)));
typedef int16_t X86s16x8 __attribute__((vector_size(16)));
typedef uint32_t X86u32x4 __attribute__((vector_size(16)));
typedef int32_t X86s32x4 __attribute__((vector_size(16)));

template <class V> X86_INLINE V mmx_lanes(uint64_t v) { return std::bit_cast<V>(v); }
template <class V> X86_INLINE uint64_t mmx_bits(V v) { return std::bit_cast<uint64_t>(v); }

// fint goes with the rest: a register that holds an mm value holds no 64-bit integer of fild.
X86_INLINE void mmx_use(X86Context& ctx) { ctx.ftop = 0; ctx.fempty = 0; ctx.fint = 0; ctx.fmmx = 1; }

// ---- add and subtract: wrapping, with signed and with unsigned saturation

X86_INLINE uint64_t mmx_paddb(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u8x8>(d) + mmx_lanes<X86u8x8>(s)); }
X86_INLINE uint64_t mmx_paddw(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u16x4>(d) + mmx_lanes<X86u16x4>(s)); }
X86_INLINE uint64_t mmx_paddd(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u32x2>(d) + mmx_lanes<X86u32x2>(s)); }
X86_INLINE uint64_t mmx_psubb(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u8x8>(d) - mmx_lanes<X86u8x8>(s)); }
X86_INLINE uint64_t mmx_psubw(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u16x4>(d) - mmx_lanes<X86u16x4>(s)); }
X86_INLINE uint64_t mmx_psubd(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u32x2>(d) - mmx_lanes<X86u32x2>(s)); }

template <class V> X86_INLINE uint64_t mmx_add_saturated(uint64_t d, uint64_t s) { return mmx_bits<V>(__builtin_elementwise_add_sat(mmx_lanes<V>(d), mmx_lanes<V>(s))); }
template <class V> X86_INLINE uint64_t mmx_sub_saturated(uint64_t d, uint64_t s) { return mmx_bits<V>(__builtin_elementwise_sub_sat(mmx_lanes<V>(d), mmx_lanes<V>(s))); }
X86_INLINE uint64_t mmx_paddsb(uint64_t d, uint64_t s) { return mmx_add_saturated<X86s8x8>(d, s); }
X86_INLINE uint64_t mmx_paddsw(uint64_t d, uint64_t s) { return mmx_add_saturated<X86s16x4>(d, s); }
X86_INLINE uint64_t mmx_paddusb(uint64_t d, uint64_t s) { return mmx_add_saturated<X86u8x8>(d, s); }
X86_INLINE uint64_t mmx_paddusw(uint64_t d, uint64_t s) { return mmx_add_saturated<X86u16x4>(d, s); }
X86_INLINE uint64_t mmx_psubsb(uint64_t d, uint64_t s) { return mmx_sub_saturated<X86s8x8>(d, s); }
X86_INLINE uint64_t mmx_psubsw(uint64_t d, uint64_t s) { return mmx_sub_saturated<X86s16x4>(d, s); }
X86_INLINE uint64_t mmx_psubusb(uint64_t d, uint64_t s) { return mmx_sub_saturated<X86u8x8>(d, s); }
X86_INLINE uint64_t mmx_psubusw(uint64_t d, uint64_t s) { return mmx_sub_saturated<X86u16x4>(d, s); }

// ---- multiply. Products are made in 32 bits, where none of them wraps

X86_INLINE uint64_t mmx_pmullw(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u16x4>(d) * mmx_lanes<X86u16x4>(s)); }
X86_INLINE uint64_t mmx_pmulhw(uint64_t d, uint64_t s) {
    const X86s32x4 p = __builtin_convertvector(mmx_lanes<X86s16x4>(d), X86s32x4) * __builtin_convertvector(mmx_lanes<X86s16x4>(s), X86s32x4);
    return mmx_bits(__builtin_convertvector(p >> 16, X86s16x4));
}
X86_INLINE uint64_t mmx_pmulhuw(uint64_t d, uint64_t s) {
    const X86u32x4 p = __builtin_convertvector(mmx_lanes<X86u16x4>(d), X86u32x4) * __builtin_convertvector(mmx_lanes<X86u16x4>(s), X86u32x4);
    return mmx_bits(__builtin_convertvector(p >> 16, X86u16x4));
}
// The one sum that wraps is that of four times -32768: 0x80000000.
X86_INLINE uint64_t mmx_pmaddwd(uint64_t d, uint64_t s) {
    const X86s32x4 p = __builtin_convertvector(mmx_lanes<X86s16x4>(d), X86s32x4) * __builtin_convertvector(mmx_lanes<X86s16x4>(s), X86s32x4);
    const X86u32x4 u = std::bit_cast<X86u32x4>(p);
    return mmx_bits(__builtin_shufflevector(u, u, 0, 2) + __builtin_shufflevector(u, u, 1, 3));
}

// ---- compares: all ones or 0 in each lane. pcmpgt is signed

X86_INLINE uint64_t mmx_pcmpeqb(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u8x8>(d) == mmx_lanes<X86u8x8>(s)); }
X86_INLINE uint64_t mmx_pcmpeqw(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u16x4>(d) == mmx_lanes<X86u16x4>(s)); }
X86_INLINE uint64_t mmx_pcmpeqd(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86u32x2>(d) == mmx_lanes<X86u32x2>(s)); }
X86_INLINE uint64_t mmx_pcmpgtb(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86s8x8>(d) > mmx_lanes<X86s8x8>(s)); }
X86_INLINE uint64_t mmx_pcmpgtw(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86s16x4>(d) > mmx_lanes<X86s16x4>(s)); }
X86_INLINE uint64_t mmx_pcmpgtd(uint64_t d, uint64_t s) { return mmx_bits(mmx_lanes<X86s32x2>(d) > mmx_lanes<X86s32x2>(s)); }

// ---- logic

X86_INLINE uint64_t mmx_pand(uint64_t d, uint64_t s) { return d & s; }
X86_INLINE uint64_t mmx_pandn(uint64_t d, uint64_t s) { return ~d & s; }
X86_INLINE uint64_t mmx_por(uint64_t d, uint64_t s) { return d | s; }
X86_INLINE uint64_t mmx_pxor(uint64_t d, uint64_t s) { return d ^ s; }

// ---- shifts. The count is the whole operand of 64 bits. From the width of a lane on, zeros come out, or copies of the sign

X86_INLINE uint64_t mmx_psllw(uint64_t d, uint64_t n) { const uint16_t c = uint16_t(n & 15); return n > 15 ? 0 : mmx_bits(mmx_lanes<X86u16x4>(d) << X86u16x4{c, c, c, c}); }
X86_INLINE uint64_t mmx_psrlw(uint64_t d, uint64_t n) { const uint16_t c = uint16_t(n & 15); return n > 15 ? 0 : mmx_bits(mmx_lanes<X86u16x4>(d) >> X86u16x4{c, c, c, c}); }
X86_INLINE uint64_t mmx_psraw(uint64_t d, uint64_t n) { const int16_t c = int16_t(n > 15 ? 15 : n); return mmx_bits(mmx_lanes<X86s16x4>(d) >> X86s16x4{c, c, c, c}); }
X86_INLINE uint64_t mmx_pslld(uint64_t d, uint64_t n) { const uint32_t c = uint32_t(n & 31); return n > 31 ? 0 : mmx_bits(mmx_lanes<X86u32x2>(d) << X86u32x2{c, c}); }
X86_INLINE uint64_t mmx_psrld(uint64_t d, uint64_t n) { const uint32_t c = uint32_t(n & 31); return n > 31 ? 0 : mmx_bits(mmx_lanes<X86u32x2>(d) >> X86u32x2{c, c}); }
X86_INLINE uint64_t mmx_psrad(uint64_t d, uint64_t n) { const int32_t c = int32_t(n > 31 ? 31 : n); return mmx_bits(mmx_lanes<X86s32x2>(d) >> X86s32x2{c, c}); }
X86_INLINE uint64_t mmx_psllq(uint64_t d, uint64_t n) { return n > 63 ? 0 : d << n; }
X86_INLINE uint64_t mmx_psrlq(uint64_t d, uint64_t n) { return n > 63 ? 0 : d >> n; }

// ---- pack: the lanes of d become the lower half, those of s the upper one. All three take signed lanes, packuswb too

X86_INLINE X86s16x8 mmx_words(uint64_t d, uint64_t s) { return __builtin_shufflevector(mmx_lanes<X86s16x4>(d), mmx_lanes<X86s16x4>(s), 0, 1, 2, 3, 4, 5, 6, 7); }
X86_INLINE uint64_t mmx_packsswb(uint64_t d, uint64_t s) {
    const X86s16x8 low = X86s16x8{} - int16_t(128), high = X86s16x8{} + int16_t(127);
    return mmx_bits(__builtin_convertvector(__builtin_elementwise_min(__builtin_elementwise_max(mmx_words(d, s), low), high), X86s8x8));
}
X86_INLINE uint64_t mmx_packuswb(uint64_t d, uint64_t s) {
    const X86s16x8 low = {}, high = X86s16x8{} + int16_t(255);
    return mmx_bits(__builtin_convertvector(__builtin_elementwise_min(__builtin_elementwise_max(mmx_words(d, s), low), high), X86u8x8));
}
X86_INLINE uint64_t mmx_packssdw(uint64_t d, uint64_t s) {
    const X86s32x4 v = __builtin_shufflevector(mmx_lanes<X86s32x2>(d), mmx_lanes<X86s32x2>(s), 0, 1, 2, 3), low = X86s32x4{} - 32768, high = X86s32x4{} + 32767;
    return mmx_bits(__builtin_convertvector(__builtin_elementwise_min(__builtin_elementwise_max(v, low), high), X86s16x4));
}

// ---- unpack: lanes of d and s in turn, d first, from the lower or the upper halves

X86_INLINE uint64_t mmx_punpcklbw(uint64_t d, uint64_t s) { return mmx_bits(__builtin_shufflevector(mmx_lanes<X86u8x8>(d), mmx_lanes<X86u8x8>(s), 0, 8, 1, 9, 2, 10, 3, 11)); }
X86_INLINE uint64_t mmx_punpckhbw(uint64_t d, uint64_t s) { return mmx_bits(__builtin_shufflevector(mmx_lanes<X86u8x8>(d), mmx_lanes<X86u8x8>(s), 4, 12, 5, 13, 6, 14, 7, 15)); }
X86_INLINE uint64_t mmx_punpcklwd(uint64_t d, uint64_t s) { return mmx_bits(__builtin_shufflevector(mmx_lanes<X86u16x4>(d), mmx_lanes<X86u16x4>(s), 0, 4, 1, 5)); }
X86_INLINE uint64_t mmx_punpckhwd(uint64_t d, uint64_t s) { return mmx_bits(__builtin_shufflevector(mmx_lanes<X86u16x4>(d), mmx_lanes<X86u16x4>(s), 2, 6, 3, 7)); }
X86_INLINE uint64_t mmx_punpckldq(uint64_t d, uint64_t s) { return (d & 0xFFFFFFFFu) | s << 32; }
X86_INLINE uint64_t mmx_punpckhdq(uint64_t d, uint64_t s) { return d >> 32 | (s & 0xFFFFFFFF00000000u); }

// ---- what the Pentium III added

X86_INLINE uint64_t mmx_pminub(uint64_t d, uint64_t s) { return mmx_bits(__builtin_elementwise_min(mmx_lanes<X86u8x8>(d), mmx_lanes<X86u8x8>(s))); }
X86_INLINE uint64_t mmx_pmaxub(uint64_t d, uint64_t s) { return mmx_bits(__builtin_elementwise_max(mmx_lanes<X86u8x8>(d), mmx_lanes<X86u8x8>(s))); }
X86_INLINE uint64_t mmx_pminsw(uint64_t d, uint64_t s) { return mmx_bits(__builtin_elementwise_min(mmx_lanes<X86s16x4>(d), mmx_lanes<X86s16x4>(s))); }
X86_INLINE uint64_t mmx_pmaxsw(uint64_t d, uint64_t s) { return mmx_bits(__builtin_elementwise_max(mmx_lanes<X86s16x4>(d), mmx_lanes<X86s16x4>(s))); }
// (d + s + 1) / 2 without the ninth bit: d + s is 2 * (d | s) - (d ^ s).
template <class V> X86_INLINE uint64_t mmx_average(uint64_t d, uint64_t s) { return mmx_bits<V>(mmx_lanes<V>(d | s) - (mmx_lanes<V>(d ^ s) >> 1)); }
X86_INLINE uint64_t mmx_pavgb(uint64_t d, uint64_t s) { return mmx_average<X86u8x8>(d, s); }
X86_INLINE uint64_t mmx_pavgw(uint64_t d, uint64_t s) { return mmx_average<X86u16x4>(d, s); }
X86_INLINE uint64_t mmx_psadbw(uint64_t d, uint64_t s) {                                 // the sum of the eight differences
    const uint64_t v = mmx_psubusb(d, s) | mmx_psubusb(s, d), two = (v & 0x00FF00FF00FF00FFu) + (v >> 8 & 0x00FF00FF00FF00FFu);      // four sums of two
    return two * 0x0001000100010001u >> 48;
}
template <unsigned Order> X86_INLINE uint64_t mmx_pshufw(uint64_t s) {
    const X86u16x4 v = mmx_lanes<X86u16x4>(s);
    return mmx_bits(__builtin_shufflevector(v, v, Order & 3, Order >> 2 & 3, Order >> 4 & 3, Order >> 6 & 3));
}
template <unsigned Lane> X86_INLINE uint32_t mmx_pextrw(uint64_t s) { return uint32_t(s >> 16 * (Lane & 3)) & 0xFFFF; }
template <unsigned Lane> X86_INLINE uint64_t mmx_pinsrw(uint64_t d, uint32_t s) {        // the lower half of s
    constexpr unsigned kAt = 16 * (Lane & 3);
    return (d & ~(uint64_t(0xFFFF) << kAt)) | uint64_t(s & 0xFFFF) << kAt;
}
// The top bits of the eight bytes. Bit 8 n times 2^(56 - 7 n) is bit 56 + n, and no other pair of factors reaches the top byte.
X86_INLINE uint32_t mmx_pmovmskb(uint64_t s) { return uint32_t((s >> 7 & 0x0101010101010101u) * 0x0102040810204080u >> 56); }
// Only the chosen bytes are written, each by itself: a chip's thread may be at work on the ones between them.
X86_INLINE void mmx_maskmovq(X86Context& ctx, uint8_t* base, uint32_t address, uint64_t value, uint64_t mask) {
    for (uint32_t n = 0; n < 8; ++n) if (mask >> (8 * n + 7) & 1) x86_store<uint8_t>(ctx, base, address + n, uint8_t(value >> 8 * n));
}

}  // namespace nue::legacy::x86
