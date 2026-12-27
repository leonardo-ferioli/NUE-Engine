// What each instruction of a vector unit does, without its time: one function for each, on the registers and the data memory. The interpreter calls them one after the other; a translated program (ps2/vu_recomp) is made
// of the same calls with constants for the fields, which the compiler folds away.
//
//   const vu::Sum v = vu::madd(r, r.vf[8], vu::all(r.vf[0].u32[3]));            madd.xyz  vf10, vf8, vf0w
//   vu::write(r.vf[10], v, 14);
//   vu::note(flags, v, 14);
//
// The upper half: a function gives four lanes, `write` puts those of `dest` where they belong, `note` works out the flags where somebody can read them. Nothing here knows when a flag, Q or P is seen: timing.hpp does.
// The lower half: functions take register numbers as decode.hpp has them. vf0 and vi0 are never written.
//
// How the numbers behave: mips/ops/ee_float.hpp, the same as the Emotion Engine's.
#pragma once

#include "nue_legacy/mips/ops/vu0.hpp"
#include "nue_legacy/ps2/vu/decode.hpp"
#include "nue_legacy/ps2/vu/vu.hpp"

#include <cstring>

namespace nue::legacy::ps2::vu {

namespace numbers = mips::ops::ee_float;
using mips::Vec4;
using mips::ops::vu0::absolute;                                                       // ABS
using mips::ops::vu0::all;                                                            // one number in all four lanes: Q, I, a lane of a register
using mips::ops::vu0::from_int;                                                       // ITOF: from_int<4>(v) is itof4
using mips::ops::vu0::maximum;                                                        // MAX
using mips::ops::vu0::minimum;                                                        // MINI
using mips::ops::vu0::rotated;                                                        // MR32: y, z, w, x
using mips::ops::vu0::to_int;                                                         // FTOI
using mips::ops::vu0::yzx;
using mips::ops::vu0::zxy;

// ---------------------------------------------------------------------------------------------------- the upper half
using Sum = numbers::Results<4>;                                                      // four results, and what happened on the way to each

inline Sum add(const Vec4& a, const Vec4& b) { return numbers::add_lanes<4>(a.u32, b.u32); }
inline Sum sub(const Vec4& a, const Vec4& b) { return numbers::sub_lanes<4>(a.u32, b.u32); }
inline Sum mul(const Vec4& a, const Vec4& b) { return numbers::mul_lanes<4>(a.u32, b.u32); }
inline Sum madd(const VuRegisters& r, const Vec4& a, const Vec4& b) { return numbers::madd_lanes<4>(r.acc.u32, r.acc_over, a.u32, b.u32); }
inline Sum msub(const VuRegisters& r, const Vec4& a, const Vec4& b) { return numbers::madd_lanes<4>(r.acc.u32, r.acc_over, a.u32, b.u32, numbers::kSign); }
inline Sum opmula(const Vec4& a, const Vec4& b) { return mul(yzx(a), zxy(b)); }                                          // always with dest = 14
inline Sum opmsub(const VuRegisters& r, const Vec4& a, const Vec4& b) { return msub(r, yzx(a), zxy(b)); }

inline void write(Vec4& to, const uint32_t (&v)[4], unsigned dest) {
    for (unsigned i = 0; i < 4; ++i) {
        const uint32_t mask = 0u - (dest >> (3 - i) & 1);
        to.u32[i] = (to.u32[i] & ~mask) | (v[i] & mask);
    }
}
inline void write(Vec4& to, const Vec4& v, unsigned dest) { write(to, v.u32, dest); }
inline void write(Vec4& to, const Sum& v, unsigned dest) { write(to, v.bits, dest); }
inline void write_acc(VuRegisters& r, const Sum& v, unsigned dest) {
    write(r.acc, v.bits, dest);
    unsigned over = 0;
    for (unsigned i = 0; i < 4; ++i) over |= (v.events[i] >> 12 & 1) << (3 - i);
    r.acc_over = uint8_t((r.acc_over & ~dest) | (over & dest));
}

// The flags after every instruction so far, seen or not. `status` here is what sums and products do to it: bits 0 to 3, and 6 to 9, which stay. The divider's bits (4, 5, 10, 11) come with Q: Timing keeps them.
struct Flags { uint32_t mac = 0, status = 0, clip = 0; };
inline constexpr uint32_t kSumStatus = 0x3CF, kDivisionStatus = 0xC30;

inline uint32_t mac_of(const Sum& v, unsigned dest) {
    uint32_t mac = 0;
    for (unsigned i = 0; i < 4; ++i) mac |= numbers::mac(v.bits[i], v.events[i], 3 - i);
    return mac & dest * 0x1111u;
}
inline uint32_t events_of(const Sum& v, unsigned dest) {
    uint32_t events = 0;
    for (unsigned i = 0; i < 4; ++i) events |= v.events[i] & (0u - (dest >> (3 - i) & 1));
    return events;
}
inline void note(Flags& f, const Sum& v, unsigned dest) {
    f.mac = mac_of(v, dest);
    f.status = numbers::status_after_sum(f.status, f.mac, events_of(v, dest));
}
// Only the bits that stay: for an instruction whose other flags nobody reads before the next one replaces them
inline void note_sticky(Flags& f, const Sum& v, unsigned dest) { f.status |= numbers::sticky(mac_of(v, dest), events_of(v, dest)); }
inline uint32_t clip(uint32_t flags, const Vec4& a, const Vec4& b) { return numbers::clip(flags, a.u32, b.u32[3]); }

// ---------------------------------------------------------------------------------------------------- the data memory
struct DataMemory {
    uint8_t* bytes = nullptr;
    uint32_t quadwords = 0;                                                           // a power of two; addresses begin again after the last one
    VuRegisters* window = nullptr;                                                    // unit 0: the registers it sees from quadword 0x400 on
};
inline constexpr uint32_t kWindow = 0x400;

// The registers of unit 1 as unit 0 sees them, 32 bits at a time, counted from quadword 0x400 on: vf0 to vf31, then vi0 to vi15 and the control registers by the numbers of cfc2, a quadword each. The same count as in
// Host::Cop2::read_unit1. Only the first lane of an integer or control register is one.
uint32_t read_window(const VuRegisters& r, uint32_t lane);
void write_window(VuRegisters& r, uint32_t lane, uint32_t v);

inline Vec4 load(const DataMemory& m, uint32_t quadword) {
    Vec4 v;
    if (m.window && (quadword & kWindow)) [[unlikely]] {
        for (unsigned i = 0; i < 4; ++i) v.u32[i] = read_window(*m.window, (quadword & 63) * 4 + i);
        return v;
    }
    std::memcpy(&v, m.bytes + size_t(quadword & (m.quadwords - 1)) * 16, 16);
    return v;
}
inline void store(const DataMemory& m, uint32_t quadword, const Vec4& v, unsigned dest) {
    if (m.window && (quadword & kWindow)) [[unlikely]] {
        for (unsigned i = 0; i < 4; ++i) if (dest >> (3 - i) & 1) write_window(*m.window, (quadword & 63) * 4 + i, v.u32[i]);
        return;
    }
    uint8_t* const to = m.bytes + size_t(quadword & (m.quadwords - 1)) * 16;
    if (dest == 15) { std::memcpy(to, &v, 16); return; }
    for (unsigned i = 0; i < 4; ++i) if (dest >> (3 - i) & 1) std::memcpy(to + 4 * i, &v.u32[i], 4);
}

// LQ ft, offset(is) and SQ fs, offset(it). LQI, SQI count up after the access, LQD, SQD down before it
inline void lq(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned ft, unsigned is, int32_t offset) { if (ft) write(r.vf[ft], load(m, r.vi[is] + uint32_t(offset)), dest); }
inline void sq(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned fs, unsigned it, int32_t offset) { store(m, r.vi[it] + uint32_t(offset), r.vf[fs], dest); }
inline void lqi(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned ft, unsigned is) {
    lq(r, m, dest, ft, is, 0);
    if (is) ++r.vi[is];
}
inline void lqd(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned ft, unsigned is) {
    if (is) --r.vi[is];
    lq(r, m, dest, ft, is, 0);
}
inline void sqi(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned fs, unsigned it) {
    sq(r, m, dest, fs, it, 0);
    if (it) ++r.vi[it];
}
inline void sqd(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned fs, unsigned it) {
    if (it) --r.vi[it];
    sq(r, m, dest, fs, it, 0);
}
// ILW it, offset(is).x: the lower half of one lane. ISW writes 32 bits, the upper half 0, to each lane of dest. ILWR and ISWR: the same with offset 0
inline void ilw(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned it, unsigned is, int32_t offset) {
    const Vec4 v = load(m, r.vi[is] + uint32_t(offset));
    if (it) for (unsigned i = 0; i < 4; ++i) if (dest >> (3 - i) & 1) r.vi[it] = uint16_t(v.u32[i]);
}
inline void isw(VuRegisters& r, const DataMemory& m, unsigned dest, unsigned it, unsigned is, int32_t offset) { store(m, r.vi[is] + uint32_t(offset), all(r.vi[it]), dest); }

// ---------------------------------------------------------------------------------------------------- integer registers, moves
inline void set_vi(VuRegisters& r, unsigned n, uint32_t v) { if (n) r.vi[n] = uint16_t(v); }
inline void iaddiu(VuRegisters& r, unsigned it, unsigned is, int32_t n) { set_vi(r, it, r.vi[is] + uint32_t(n)); }      // IADDI too
inline void isubiu(VuRegisters& r, unsigned it, unsigned is, int32_t n) { set_vi(r, it, r.vi[is] - uint32_t(n)); }
inline void iadd(VuRegisters& r, unsigned id, unsigned is, unsigned it) { set_vi(r, id, uint32_t(r.vi[is]) + r.vi[it]); }
inline void isub(VuRegisters& r, unsigned id, unsigned is, unsigned it) { set_vi(r, id, uint32_t(r.vi[is]) - r.vi[it]); }
inline void iand(VuRegisters& r, unsigned id, unsigned is, unsigned it) { set_vi(r, id, r.vi[is] & r.vi[it]); }
inline void ior(VuRegisters& r, unsigned id, unsigned is, unsigned it) { set_vi(r, id, r.vi[is] | r.vi[it]); }

inline void move(VuRegisters& r, unsigned dest, unsigned ft, unsigned fs) { if (ft) { const Vec4 v = r.vf[fs]; write(r.vf[ft], v, dest); } }
inline void mr32(VuRegisters& r, unsigned dest, unsigned ft, unsigned fs) { if (ft) write(r.vf[ft], rotated(r.vf[fs]), dest); }
inline void mtir(VuRegisters& r, unsigned it, unsigned fs, unsigned fsf) { set_vi(r, it, r.vf[fs].u32[fsf]); }
inline void mfir(VuRegisters& r, unsigned dest, unsigned ft, unsigned is) { if (ft) write(r.vf[ft], all(uint32_t(int32_t(int16_t(r.vi[is])))), dest); }
inline void mfp(VuRegisters& r, unsigned dest, unsigned ft, uint32_t p) { if (ft) write(r.vf[ft], all(p), dest); }
inline void xtop(VuRegisters& r, unsigned it, uint32_t top) { set_vi(r, it, top & 0x3FF); }
inline void xitop(VuRegisters& r, unsigned it, uint32_t itop, unsigned unit) { set_vi(r, it, itop & (unit ? 0x3FFu : 0xFFu)); }

inline void rinit(VuRegisters& r, unsigned fs, unsigned fsf) { r.r = numbers::random_from(r.vf[fs].u32[fsf]); }
inline void rxor(VuRegisters& r, unsigned fs, unsigned fsf) { r.r = numbers::random_from(r.r ^ r.vf[fs].u32[fsf]); }
inline void rget(VuRegisters& r, unsigned dest, unsigned ft) { if (ft) write(r.vf[ft], all(r.r), dest); }
inline void rnext(VuRegisters& r, unsigned dest, unsigned ft) {
    r.r = numbers::random_next(r.r);
    rget(r, dest, ft);
}

// ---------------------------------------------------------------------------------------------------- reading the flags, which the caller has from Timing
inline void fsand(VuRegisters& r, unsigned it, uint32_t status, uint32_t n) { set_vi(r, it, status & n); }
inline void fsor(VuRegisters& r, unsigned it, uint32_t status, uint32_t n) { set_vi(r, it, status | n); }
inline void fseq(VuRegisters& r, unsigned it, uint32_t status, uint32_t n) { set_vi(r, it, status == n); }
inline void fmand(VuRegisters& r, unsigned it, uint32_t mac, unsigned is) { set_vi(r, it, mac & r.vi[is]); }
inline void fmor(VuRegisters& r, unsigned it, uint32_t mac, unsigned is) { set_vi(r, it, mac | r.vi[is]); }
inline void fmeq(VuRegisters& r, unsigned it, uint32_t mac, unsigned is) { set_vi(r, it, mac == r.vi[is]); }
inline void fcand(VuRegisters& r, uint32_t clip, uint32_t n) { r.vi[1] = (clip & n) != 0; }
inline void fcor(VuRegisters& r, uint32_t clip, uint32_t n) { r.vi[1] = (clip | n) == 0xFFFFFF; }
inline void fceq(VuRegisters& r, uint32_t clip, uint32_t n) { r.vi[1] = clip == n; }
inline void fcget(VuRegisters& r, unsigned it, uint32_t clip) { set_vi(r, it, clip & 0xFFF); }

// ---------------------------------------------------------------------------------------------------- branches: does this one go, with these numbers in is and it?
constexpr bool branches(Lower op, uint32_t is, uint32_t it) {
    const int32_t s = int32_t(is & 0x7FFF) - int32_t(is & 0x8000);
    switch (op) {
    case Lower::ibeq: return (is & 0xFFFF) == (it & 0xFFFF);
    case Lower::ibne: return (is & 0xFFFF) != (it & 0xFFFF);
    case Lower::ibltz: return s < 0;
    case Lower::ibgtz: return s > 0;
    case Lower::iblez: return s <= 0;
    case Lower::ibgez: return s >= 0;
    default: return is_branch(op);
    }
}

// ---------------------------------------------------------------------------------------------------- Q: DIV fs.fsf, ft.ftf; SQRT ft.ftf; RSQRT fs.fsf, ft.ftf
inline numbers::Result div(const VuRegisters& r, unsigned fs, unsigned fsf, unsigned ft, unsigned ftf) { return numbers::div(r.vf[fs].u32[fsf], r.vf[ft].u32[ftf]); }
inline numbers::Result sqrt(const VuRegisters& r, unsigned ft, unsigned ftf) { return numbers::sqrt(r.vf[ft].u32[ftf]); }
inline numbers::Result rsqrt(const VuRegisters& r, unsigned fs, unsigned fsf, unsigned ft, unsigned ftf) { return numbers::rsqrt(r.vf[fs].u32[fsf], r.vf[ft].u32[ftf]); }

// ---------------------------------------------------------------------------------------------------- P: the elementary functions of unit 1 (elementary.cpp). None of them touches a flag
uint32_t esadd(const Vec4& v);                                                        // x * x + y * y + z * z
uint32_t ersadd(const Vec4& v);                                                       // 1 / esadd
uint32_t eleng(const Vec4& v);                                                        // the root of esadd
uint32_t erleng(const Vec4& v);                                                       // 1 / eleng
uint32_t esum(const Vec4& v);                                                         // x + y + z + w
uint32_t eatanxy(const Vec4& v);                                                      // the angle whose tangent is y / x, z / x
uint32_t eatanxz(const Vec4& v);
uint32_t esqrt(uint32_t x);
uint32_t ersqrt(uint32_t x);
uint32_t ercpr(uint32_t x);                                                           // 1 / x
uint32_t esin(uint32_t x);                                                            // from -pi / 2 to pi / 2
uint32_t eatan(uint32_t x);                                                           // from 0 to 1
uint32_t eexp(uint32_t x);                                                            // e to the power of -x, for x >= 0
// The one of these that an instruction asks for
uint32_t elementary(const Instruction& i, const VuRegisters& r);

// ---------------------------------------------------------------------------------------------------- XGKICK
// How long the packet is that begins at this quadword: GIF tags with their data, up to the one that says it is the last. As long as the memory when none does.
uint32_t packet_quadwords(const DataMemory& m, uint32_t quadword);

}  // namespace nue::legacy::ps2::vu
