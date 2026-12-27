// Vector unit 0 as coprocessor 2 of the Emotion Engine (macro mode): four lanes at a time, on the registers in the context. Called by generated code and by the interpreter. How numbers behave: ops/ee_float.hpp.
//
//   put<14>(ctx.vf[3], add<14, true>(ctx, ctx.vf[1], ctx.vf[2]));                  vadd.xyz  $vf3, $vf1, $vf2
//   put_acc<15>(ctx, mul<15, false>(ctx, ctx.vf[1], all(ctx.vf[2].u32[0])));       vmulax.xyzw $ACC, $vf1, $vf2x
//   put<15>(ctx.vf[3], maximum(ctx.vf[1], ctx.vf[2]));                             vmax.xyzw $vf3, $vf1, $vf2
//
// The first template argument is the field of the instruction that says which lanes are written: 8 is x, 4 y, 2 z, 1 w. Operations return their result and never write in place, so the destination may be one of the
// operands; register 0 as a destination is the caller's business (it stays 0, 0, 0, 1), and the flags are written all the same.
//
// The second argument, of the operations that change the flags: true writes all of them. With false the MAC flags and bits 0 to 3 of status, which every such instruction replaces, are left as they were; the
// recompiler chooses it when it sees that nobody reads them before they are replaced (src/legacy/mips/emit/vu0_flags.cpp). The bits of status that stay (6 to 11) and the overflow of the accumulator are kept in
// both cases.
//
// In macro mode an instruction is over before the next one: Q, the flags and the integer registers have their new value at once.
#pragma once

#include "nue_legacy/mips/memory.hpp"
#include "nue_legacy/mips/ops/ee_float.hpp"

#include <cstring>

namespace nue::legacy::mips::ops::vu0 {

constexpr bool writes(unsigned dest, unsigned lane) { return (dest >> (3 - lane) & 1) != 0; }

// The same number in every lane: Q, I, a random number, or one lane of a register
inline Vec4 all(uint32_t v) {
    Vec4 r;
    for (unsigned i = 0; i < 4; ++i) r.u32[i] = v;
    return r;
}
inline Reg128 to_general(const Vec4& v) {
    Reg128 r;
    std::memcpy(&r, &v, 16);
    return r;
}
inline Vec4 to_vector(const Reg128& v) {
    Vec4 r;
    std::memcpy(&r, &v, 16);
    return r;
}

template <unsigned Dest> inline void put(Vec4& to, const Vec4& v) {
    static_assert(Dest < 16);
    for (unsigned i = 0; i < 4; ++i) if (writes(Dest, i)) to.u32[i] = v.u32[i];
}

// ---------------------------------------------------------------------------------------------------- sums and products
// What the four adders leave. The flags are in the context already; `over` is for the accumulator: which lanes went over the largest number.
struct Sums { Vec4 v; uint8_t over; };
template <unsigned Dest> inline void put(Vec4& to, const Sums& r) { put<Dest>(to, r.v); }
template <unsigned Dest, class Context> inline void put_acc(Context& ctx, const Sums& r) {
    put<Dest>(ctx.vacc, r.v);
    ctx.vacc_over = uint8_t((ctx.vacc_over & ~Dest) | r.over);
}

template <unsigned Dest, bool Flags, class Context> inline Sums note(Context& ctx, const ee_float::Results<4>& r) {
    Sums out;
    uint32_t mac = 0, events = 0;
    for (unsigned i = 0; i < 4; ++i) {
        out.v.u32[i] = r.bits[i];
        if (!writes(Dest, i)) continue;
        mac |= ee_float::mac(r.bits[i], r.events[i], 3 - i);
        events |= r.events[i];
    }
    if constexpr (Flags) {
        ctx.vu_mac = mac;
        ctx.vu_status = ee_float::status_after_sum(ctx.vu_status, mac, events);
    } else {
        ctx.vu_status |= ee_float::sticky(mac, events);
    }
    out.over = uint8_t(mac >> 12);
    return out;
}

template <unsigned Dest, bool Flags, class Context> inline Sums add(Context& ctx, const Vec4& a, const Vec4& b) { return note<Dest, Flags>(ctx, ee_float::add_lanes<4>(a.u32, b.u32)); }
template <unsigned Dest, bool Flags, class Context> inline Sums sub(Context& ctx, const Vec4& a, const Vec4& b) { return note<Dest, Flags>(ctx, ee_float::sub_lanes<4>(a.u32, b.u32)); }
template <unsigned Dest, bool Flags, class Context> inline Sums mul(Context& ctx, const Vec4& a, const Vec4& b) { return note<Dest, Flags>(ctx, ee_float::mul_lanes<4>(a.u32, b.u32)); }
template <unsigned Dest, bool Flags, class Context> inline Sums madd(Context& ctx, const Vec4& a, const Vec4& b) {
    return note<Dest, Flags>(ctx, ee_float::madd_lanes<4>(ctx.vacc.u32, ctx.vacc_over, a.u32, b.u32));
}
template <unsigned Dest, bool Flags, class Context> inline Sums msub(Context& ctx, const Vec4& a, const Vec4& b) {
    return note<Dest, Flags>(ctx, ee_float::madd_lanes<4>(ctx.vacc.u32, ctx.vacc_over, a.u32, b.u32, ee_float::kSign));
}
// The two halves of a cross product: a.yzx * b.zxy, and what is in the accumulator less that.
inline Vec4 yzx(const Vec4& v) { return Vec4{.u32 = {v.u32[1], v.u32[2], v.u32[0], 0}}; }
inline Vec4 zxy(const Vec4& v) { return Vec4{.u32 = {v.u32[2], v.u32[0], v.u32[1], 0}}; }
template <unsigned Dest, bool Flags, class Context> inline Sums opmula(Context& ctx, const Vec4& a, const Vec4& b) { return mul<Dest, Flags>(ctx, yzx(a), zxy(b)); }
template <unsigned Dest, bool Flags, class Context> inline Sums opmsub(Context& ctx, const Vec4& a, const Vec4& b) { return msub<Dest, Flags>(ctx, yzx(a), zxy(b)); }

// ---------------------------------------------------------------------------------------------------- lane by lane, without flags
template <class F> inline Vec4 each(const Vec4& a, F f) {
    Vec4 r;
    for (unsigned i = 0; i < 4; ++i) r.u32[i] = f(a.u32[i]);
    return r;
}
inline Vec4 maximum(const Vec4& a, const Vec4& b) {
    Vec4 r;
    for (unsigned i = 0; i < 4; ++i) r.u32[i] = ee_float::maximum(a.u32[i], b.u32[i]);
    return r;
}
inline Vec4 minimum(const Vec4& a, const Vec4& b) {
    Vec4 r;
    for (unsigned i = 0; i < 4; ++i) r.u32[i] = ee_float::minimum(a.u32[i], b.u32[i]);
    return r;
}
inline Vec4 absolute(const Vec4& v) { return each(v, [](uint32_t x) { return x & ee_float::kLargest; }); }
template <unsigned Places> inline Vec4 to_int(const Vec4& v) { return each(v, [](uint32_t x) { return ee_float::to_int<Places>(x); }); }           // vftoi
template <unsigned Places> inline Vec4 from_int(const Vec4& v) { return each(v, [](uint32_t x) { return ee_float::from_int<Places>(x); }); }       // vitof
inline Vec4 rotated(const Vec4& v) { return Vec4{.u32 = {v.u32[1], v.u32[2], v.u32[3], v.u32[0]}}; }                                              // vmr32

// ---------------------------------------------------------------------------------------------------- the divider: Q, and the bits of status that are its own
template <class Context> inline void note_division(Context& ctx, const ee_float::Result& r) {
    ctx.vu_q.u32 = r.bits;
    ctx.vu_status = ee_float::status_after_division(ctx.vu_status, r.events);
}
template <class Context> inline void div(Context& ctx, uint32_t a, uint32_t b) { note_division(ctx, ee_float::div(a, b)); }
template <class Context> inline void sqrt(Context& ctx, uint32_t v) { note_division(ctx, ee_float::sqrt(v)); }
template <class Context> inline void rsqrt(Context& ctx, uint32_t a, uint32_t b) { note_division(ctx, ee_float::rsqrt(a, b)); }

// ---------------------------------------------------------------------------------------------------- the unit's data memory
// 4 KiB, which the EE sees at 0x11004000. Addresses are in quadwords and begin again after the last one; from 0x400 on they are the registers of unit 1, which only the bridge knows (Host::Cop2::read_unit1).
inline constexpr uint32_t kDataMemory = 0x11004000u, kQuadwords = 0x100u, kUnit1 = 0x400u;
constexpr uint32_t data_address(uint32_t quadword) { return kDataMemory + quadword % kQuadwords * 16; }
constexpr uint32_t unit1_lane(uint32_t quadword, unsigned lane) { return (quadword & 0x3Fu) * 4 + lane; }

template <class Memory, unsigned Dest, class Context> inline Vec4 load(Context& ctx, uint8_t* base, uint32_t pc, uint32_t quadword) {
    Vec4 v = {};
    if (quadword & kUnit1) [[unlikely]] {
        for (unsigned i = 0; i < 4; ++i) if (writes(Dest, i)) v.u32[i] = uint32_t(ctx.host->cop2(ctx, base, pc, Host<Context>::Cop2::read_unit1, unit1_lane(quadword, i), 0));
        return v;
    }
    return to_vector(load_memory128<Memory>(base, data_address(quadword)));
}
template <class Memory, unsigned Dest, class Context> inline void store(Context& ctx, uint8_t* base, uint32_t pc, uint32_t quadword, const Vec4& v) {
    if (quadword & kUnit1) [[unlikely]] {
        for (unsigned i = 0; i < 4; ++i) if (writes(Dest, i)) ctx.host->cop2(ctx, base, pc, Host<Context>::Cop2::write_unit1, unit1_lane(quadword, i), v.u32[i]);
        return;
    }
    const uint32_t at = data_address(quadword);
    if (Dest == 15) return store_memory128<Memory>(base, at, to_general(v));
    for (unsigned i = 0; i < 4; ++i) if (writes(Dest, i)) store_memory<Memory, uint32_t>(base, at + 4 * i, v.u32[i]);
}

// vlqi, vlqd, vsqi, vsqd: ft and is, fs and it by number. The integer register counts up after the access, or down before it; the register that is always 0 does neither.
template <class Memory, unsigned Dest, class Context> inline void lqi(Context& ctx, uint8_t* base, uint32_t pc, unsigned ft, unsigned is) {
    const uint32_t at = ctx.vi[is];
    if (ft) put<Dest>(ctx.vf[ft], load<Memory, Dest>(ctx, base, pc, at));
    if (is) ctx.vi[is] = uint16_t(at + 1);
}
template <class Memory, unsigned Dest, class Context> inline void lqd(Context& ctx, uint8_t* base, uint32_t pc, unsigned ft, unsigned is) {
    if (is) ctx.vi[is] = uint16_t(ctx.vi[is] - 1);
    if (ft) put<Dest>(ctx.vf[ft], load<Memory, Dest>(ctx, base, pc, ctx.vi[is]));
}
template <class Memory, unsigned Dest, class Context> inline void sqi(Context& ctx, uint8_t* base, uint32_t pc, unsigned fs, unsigned it) {
    const uint32_t at = ctx.vi[it];
    store<Memory, Dest>(ctx, base, pc, at, ctx.vf[fs]);
    if (it) ctx.vi[it] = uint16_t(at + 1);
}
template <class Memory, unsigned Dest, class Context> inline void sqd(Context& ctx, uint8_t* base, uint32_t pc, unsigned fs, unsigned it) {
    if (it) ctx.vi[it] = uint16_t(ctx.vi[it] - 1);
    store<Memory, Dest>(ctx, base, pc, ctx.vi[it], ctx.vf[fs]);
}
// vilwr, viswr: one lane of a quadword, of which an integer register has the lower half. Stored, the upper half becomes 0.
template <class Memory, unsigned Dest, class Context> inline void ilwr(Context& ctx, uint8_t* base, uint32_t pc, unsigned it, unsigned is) {
    const Vec4 v = load<Memory, Dest>(ctx, base, pc, ctx.vi[is]);
    if (it) for (unsigned i = 0; i < 4; ++i) if (writes(Dest, i)) ctx.vi[it] = uint16_t(v.u32[i]);
}
template <class Memory, unsigned Dest, class Context> inline void iswr(Context& ctx, uint8_t* base, uint32_t pc, unsigned it, unsigned is) {
    store<Memory, Dest>(ctx, base, pc, ctx.vi[is], all(ctx.vi[it]));
}

}  // namespace nue::legacy::mips::ops::vu0
