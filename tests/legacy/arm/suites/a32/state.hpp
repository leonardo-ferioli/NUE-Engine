// The registers of a 32-bit processor in one layout, for what the suites compare: recompiled code on its context, an interpreter, and the states that SingleStepTests
// recorded, whose first 37 words these are.
#pragma once
#include "nue_legacy/arm/a32/run.hpp"

#include <cstdint>
#include <string>
#include <utility>

namespace arm_suite {

struct State {
    uint32_t r[16];                                         // r8 to r14: those of user mode, whatever mode runs. r15: the instruction that is next
    uint32_t fiq[7], svc[2], abt[2], irq[2], und[2];        // r8 to r14 and r13, r14 of the other modes
    uint32_t cpsr, spsr[5];                                 // fiq, svc, abt, irq, und
};
static_assert(sizeof(State) == 37 * 4);

inline constexpr uint32_t kThumbBit = 0x20, kFlags = 0xF0000000, kSticky = 0x08000000;
inline bool thumb(const State& s) { return s.cpsr & kThumbBit; }

// A register as a mode sees it.
inline uint32_t& reg(State& s, uint32_t mode, uint32_t n) {
    using namespace nue::legacy::arm;
    const bool stack = n == 13 || n == 14;
    switch (mode & kModeBits) {
        case kModeFiq: return n >= 8 && n < 15 ? s.fiq[n - 8] : s.r[n];
        case kModeSupervisor: return stack ? s.svc[n - 13] : s.r[n];
        case kModeAbort: return stack ? s.abt[n - 13] : s.r[n];
        case kModeIrq: return stack ? s.irq[n - 13] : s.r[n];
        case kModeUndefined: return stack ? s.und[n - 13] : s.r[n];
        default: return s.r[n];
    }
}
inline bool has_saved_status(uint32_t mode) {
    using namespace nue::legacy::arm;
    mode &= kModeBits;
    return mode == kModeFiq || mode == kModeSupervisor || mode == kModeAbort || mode == kModeIrq || mode == kModeUndefined;
}

// Into the context of recompiled code and back. c.r[15] is a key: the address with the state in bit 0.
inline void put(nue::legacy::arm::A32Context& c, State s) {
    using namespace nue::legacy::arm;
    const uint32_t mode = s.cpsr & kModeBits;
    for (uint32_t n = 0; n < 15; ++n) c.r[n] = reg(s, mode, n);
    c.r[15] = s.r[15] | uint32_t(thumb(s));
    for (uint32_t n = 0; n < 5; ++n) c.fiq_r8_r12[n] = mode == kModeFiq ? s.r[8 + n] : s.fiq[n];
    constexpr uint32_t kModeOf[kBanks] = {kModeUser, kModeFiq, kModeIrq, kModeSupervisor, kModeAbort, kModeUndefined};
    for (uint32_t bank = 0; bank < kBanks; ++bank) for (uint32_t n = 0; n < 2; ++n) c.bank_r13_r14[bank][n] = reg(s, kModeOf[bank], 13 + n);
    c.bank_spsr[kBankFiq] = s.spsr[0];
    c.bank_spsr[kBankSupervisor] = s.spsr[1];
    c.bank_spsr[kBankAbort] = s.spsr[2];
    c.bank_spsr[kBankIrq] = s.spsr[3];
    c.bank_spsr[kBankUndefined] = s.spsr[4];
    c.n = s.cpsr >> 31;
    c.z = s.cpsr >> 30 & 1;
    c.c = s.cpsr >> 29 & 1;
    c.v = s.cpsr >> 28 & 1;
    c.q = s.cpsr >> 27 & 1;
    c.ge = 0;
    c.mode = s.cpsr & (kModeBits | kFiqOff | kIrqOff);
}
inline State get(const nue::legacy::arm::A32Context& c) {
    using namespace nue::legacy::arm;
    State s{};
    const uint32_t mode = c.mode & kModeBits;
    constexpr uint32_t kModeOf[kBanks] = {kModeUser, kModeFiq, kModeIrq, kModeSupervisor, kModeAbort, kModeUndefined};
    for (uint32_t n = 0; n < 5; ++n) (mode == kModeFiq ? s.r[8 + n] : s.fiq[n]) = c.fiq_r8_r12[n];
    for (uint32_t bank = 0; bank < kBanks; ++bank) for (uint32_t n = 0; n < 2; ++n) reg(s, kModeOf[bank], 13 + n) = c.bank_r13_r14[bank][n];
    for (uint32_t n = 0; n < 15; ++n) reg(s, mode, n) = c.r[n];                    // the bank that runs is in r, and what lies in its place in the context is old
    s.r[15] = c.r[15] & ~1u;
    s.spsr[0] = c.bank_spsr[kBankFiq];
    s.spsr[1] = c.bank_spsr[kBankSupervisor];
    s.spsr[2] = c.bank_spsr[kBankAbort];
    s.spsr[3] = c.bank_spsr[kBankIrq];
    s.spsr[4] = c.bank_spsr[kBankUndefined];
    s.cpsr = a32_status(c, c.r[15] & 1);
    return s;
}

// What of a state counts: bits of the status registers.
struct Counts { uint32_t cpsr = 0xF00000FF, spsr = 0xF00000FF; };
// "" when they are the same, or each register that differs: "r3 00000001, not 00000002".
std::string difference(const State& is, const State& wanted, const Counts& counts = {});

}  // namespace arm_suite
