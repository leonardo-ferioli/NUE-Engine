// What the text that nue_ps2_vu_recomp writes is made of, besides the operations of vu/operations.hpp. A translated program looks like this:
//
//   [[gnu::flatten]] uint32_t vu1_0040_0040_0123456789abcdef(VectorUnit& unit) {
//       static constexpr Way kWays[] = {...};                                      the places where the program can leave its translation
//       VuRegisters r = unit.registers;                                            a copy: the compiler keeps what it needs of it in the host's registers
//       Flight f(r);                                                               the values that are on their way
//       ...
//   b3:
//       if (f.t + 12 > limit) [[unlikely]] { way = 3; goto leave; }                12 cycles to the end of this block
//       {   // 0048  madd.xyz vf10, vf8, vf0w | lqi.xyzw vf4, (vi5++)
//           const Sum s = acc_plus(r.acc, r.acc_over, r.vf[8], vu::all(r.vf[0].u32[3]));
//           collect(f.tally[0], s, 14);
//           vu::write(r.vf[10], s, 14);
//           vu::lqi(r, m, 15, 4, 5);
//       }
//       ...
//   leave:
//       return run_on(unit, r, f, kProgram, kWays[way]);                           from here on it is interpreted
//   }
//
// The pipelines are not here: when Q arrives, or which of the last flags an instruction sees, was worked out while the program was translated (pipeline.hpp).
//
// `r` and `f` never have their address taken: functions that the compiler may decide not to put in place get copies. Otherwise every operation would go through memory.
#pragma once

#include "nue_legacy/ps2/vu/operations.hpp"
#include "nue_legacy/ps2/vu_recomp/pipeline.hpp"

#include <algorithm>
#include <cstdint>

namespace nue::legacy::ps2::vu_recomp {

namespace numbers = vu::numbers;
using mips::Vec4;
using vu::DataMemory;
using vu::Sum;

// ---------------------------------------------------------------------------------------------------- the bits of status that stay
// An instruction adds four bits for each lane. They are collected lane by lane, where the numbers are, and put together when somebody looks: bit 0 zero, 31 sign, 8 and 16 underflow, 12 overflow (numbers::Event).
[[gnu::always_inline]] inline void collect(Vec4& tally, const Sum& v, unsigned dest) {
    for (unsigned i = 0; i < 4; ++i) {
        const uint32_t mask = 0u - (dest >> (3 - i) & 1), zero = (v.bits[i] & numbers::kLargest) == 0 || (v.events[i] & numbers::kUnderflow) ? 1u : 0u;
        tally.u32[i] |= ((v.bits[i] & numbers::kSign) | v.events[i] | zero) & mask;
    }
}
constexpr uint32_t together(uint32_t any) { return (any & 1) << 6 | (any >> 31) << 7 | ((any >> 8 | any >> 16) & 1) << 8 | (any >> 12 & 1) << 9; }
[[gnu::always_inline]] inline uint32_t together(const Vec4& tally) { return together(tally.u32[0] | tally.u32[1] | tally.u32[2] | tally.u32[3]); }
[[gnu::always_inline]] inline Vec4 apart(uint32_t status) {
    Vec4 tally = {};
    tally.u32[0] = (status >> 6 & 1) | (status >> 7 & 1) << 31 | (status >> 8 & 1) << 8 | (status >> 9 & 1) << 12;
    return tally;
}

// ---------------------------------------------------------------------------------------------------- what is on its way
// Lists have the newest version first; how many of them count, Pipeline knows.
struct Flight {
    uint64_t t = 0;                                              // cycles since the program began, with the pair that began last
    uint64_t kick_begin = 0, kick_end = 0;                       // the packet of the last XGKICK: when it begins, and when the one before it is gone
    uint32_t packet = 0;                                         // the quadword of a packet that has not begun
    uint32_t mac[kVersions] = {}, low[kVersions] = {}, clip[kVersions] = {};             // low: bits 0 to 3 of status
    Vec4 tally[kVersions] = {};                                  // the bits of status that stay, but for the divider's
    uint32_t old[kOldValues] = {};                               // an integer register before the last pairs that calculated it
    uint32_t division = 0;                                       // the divider's bits of status
    uint32_t q_next = 0, q_events = 0, p_next = 0;
    // Where the program leaves its translation
    uint32_t after = 0;                                          // where a jump through a register goes
    uint32_t wait = 0;                                           // cycles that have passed since the last pair began: a packet holds the program up

    explicit Flight(const VuRegisters& r) {
        mac[0] = r.mac;
        low[0] = r.status & numbers::kStatusSums;
        clip[0] = r.clip;
        tally[0] = apart(r.status);
        division = r.status & vu::kDivisionStatus;
    }
};

[[gnu::always_inline]] inline void arrive_q(VuRegisters& r, Flight& f) {
    r.q.u32 = f.q_next;
    f.division = numbers::status_after_division(f.division, f.q_events);
}
[[gnu::always_inline]] inline void arrive_p(VuRegisters& r, Flight& f) { r.p.u32 = f.p_next; }
[[gnu::always_inline]] inline void arrive_sticky(Flight& f, uint32_t bits) { f.division = (f.division & numbers::kStatusDivision) | bits; }
[[gnu::always_inline]] inline void divide(Flight& f, const numbers::Result& v) {
    f.q_next = v.bits;
    f.q_events = v.events;
}
// The end of a program: everything has arrived, and the newest flags are those of the registers
[[gnu::always_inline]] inline void land(VuRegisters& r, const Flight& f) {
    r.mac = f.mac[0];
    r.status = f.low[0] | together(f.tally[0]) | f.division;
    r.clip = f.clip[0];
}

// ---------------------------------------------------------------------------------------------------- sums and products, of copies
inline Sum plus(Vec4 a, Vec4 b) { return vu::add(a, b); }
inline Sum minus(Vec4 a, Vec4 b) { return vu::sub(a, b); }
inline Sum times(Vec4 a, Vec4 b) { return vu::mul(a, b); }
inline Sum acc_plus(Vec4 acc, unsigned over, Vec4 a, Vec4 b) { return numbers::madd_lanes<4>(acc.u32, over, a.u32, b.u32); }
inline Sum acc_minus(Vec4 acc, unsigned over, Vec4 a, Vec4 b) { return numbers::madd_lanes<4>(acc.u32, over, a.u32, b.u32, numbers::kSign); }

// ---------------------------------------------------------------------------------------------------- the console around the program
// A place where a program can leave its translation, and what its pipelines are like there. With `jump` the pair at `at` is followed by the one at Flight::after.
struct Way {
    uint16_t at = 0, after = 0;
    bool last = false, jump = false;                             // last: the program ends with this pair
    Pipeline state;
};
struct TranslatedProgram {
    const char* name;                                            // of the file it was made from, without its ending: programs.hpp
    uint32_t start;
};

template <unsigned Unit> inline bool fits(const VectorUnit& unit) { return unit.number() == Unit && unit.code().size() == kCodeBytes[Unit] && unit.data().size() == kDataBytes[Unit]; }

// Behind the window of a unit 0 that was not given a unit 1
VuRegisters& nobody();
template <unsigned Unit> inline DataMemory data_memory(const VectorUnit& unit) {
    if constexpr (Unit == 0) return {unit.data().data(), kDataBytes[0] / 16, unit.unit1 ? &unit.unit1->registers : &nobody()};
    else return {unit.data().data(), kDataBytes[1] / 16, nullptr};
}

// The packet at this quadword begins in cycle `begin`: VectorUnit::kick hears of it. Returns the cycle in which it is gone.
uint64_t begin_packet(VectorUnit& unit, DataMemory memory, uint32_t quadword, uint64_t begin);

// The rest of a program without its translation: the pipelines are followed while it runs, as the tool does it. For what the tool could not know or left out: a jump through a register to a place that is not among those it
// found, more states of a place than it was allowed to translate, and the end of VectorUnit::limit. Returns the cycles of the whole program.
uint32_t run_on(VectorUnit& unit, VuRegisters r, Flight f, const TranslatedProgram& program, const Way& way);

}  // namespace nue::legacy::ps2::vu_recomp
