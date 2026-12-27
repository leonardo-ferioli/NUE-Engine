// The registers of armajitto's interpreters (interp/arm/registers.hpp) from the common state and back.
#pragma once
#include "armajitto/interp/arm/registers.hpp"
#include "suites/a32/state.hpp"

namespace arm_suite {

// The banks as armajitto keeps them: r8 to r14 of each, of which r8 to r12 count for user mode and FIQ alone. The bank of the mode that runs is in `regs`.
inline void load(::interp::arm::Registers& to, State s) {
    namespace a = ::interp::arm;
    const uint32_t mode = s.cpsr & 31;
    for (uint32_t n = 0; n < 15; ++n) to.regs[n] = reg(s, mode, n);
    to.regs[15] = s.r[15];
    for (uint32_t n = 0; n < 7; ++n) {
        to.bankregs[a::Bank_User][n] = s.r[8 + n];
        to.bankregs[a::Bank_FIQ][n] = s.fiq[n];
    }
    for (uint32_t n = 0; n < 2; ++n) {
        to.bankregs[a::Bank_Supervisor][5 + n] = s.svc[n];
        to.bankregs[a::Bank_Abort][5 + n] = s.abt[n];
        to.bankregs[a::Bank_IRQ][5 + n] = s.irq[n];
        to.bankregs[a::Bank_Undefined][5 + n] = s.und[n];
    }
    to.cpsr.u32 = s.cpsr;
    to.spsr[a::Bank_FIQ].u32 = s.spsr[0];
    to.spsr[a::Bank_Supervisor].u32 = s.spsr[1];
    to.spsr[a::Bank_Abort].u32 = s.spsr[2];
    to.spsr[a::Bank_IRQ].u32 = s.spsr[3];
    to.spsr[a::Bank_Undefined].u32 = s.spsr[4];
}
inline void save(const ::interp::arm::Registers& from, State& s) {
    namespace a = ::interp::arm;
    s.cpsr = from.cpsr.u32;
    for (uint32_t n = 0; n < 7; ++n) {
        s.r[8 + n] = from.bankregs[a::Bank_User][n];
        s.fiq[n] = from.bankregs[a::Bank_FIQ][n];
    }
    for (uint32_t n = 0; n < 2; ++n) {
        s.svc[n] = from.bankregs[a::Bank_Supervisor][5 + n];
        s.abt[n] = from.bankregs[a::Bank_Abort][5 + n];
        s.irq[n] = from.bankregs[a::Bank_IRQ][5 + n];
        s.und[n] = from.bankregs[a::Bank_Undefined][5 + n];
    }
    for (uint32_t n = 0; n < 15; ++n) reg(s, s.cpsr & 31, n) = from.regs[n];
    s.r[15] = from.regs[15];
    s.spsr[0] = from.spsr[a::Bank_FIQ].u32;
    s.spsr[1] = from.spsr[a::Bank_Supervisor].u32;
    s.spsr[2] = from.spsr[a::Bank_Abort].u32;
    s.spsr[3] = from.spsr[a::Bank_IRQ].u32;
    s.spsr[4] = from.spsr[a::Bank_Undefined].u32;
}

}  // namespace arm_suite
