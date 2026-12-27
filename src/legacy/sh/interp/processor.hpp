// What the groups of instructions of the interpreter work with: the processor that runs, for the length of one step. A group does an instruction and returns true, or returns false without doing anything when it is not one
// of its own, as the groups of the emitter do (emit/groups.hpp). What an instruction means when it is more than a line of C++ is in nue_legacy/sh/ops, for both of them.
#pragma once

#include "isa/isa.hpp"
#include "nue_legacy/sh/interp/interpreter.hpp"
#include "nue_legacy/sh/ops/status.hpp"

namespace nue::legacy::sh::interp {

using isa::Instruction;
using isa::Op;

struct Processor {
    Context& ctx;
    uint8_t* const base;
    const Profile profile;
    const Access& access;

    uint32_t load(uint32_t address, unsigned bytes) const { return uint32_t(access.load(ctx, base, address, bytes)); }               // 1, 2, 4: the unsigned number
    void store(uint32_t address, uint32_t value, unsigned bytes) const { access.store(ctx, base, address, value, bytes); }
    void write_sr(uint32_t value) const { if (profile == Profile::sh4) ops::status::write_sr<Profile::sh4>(ctx, value); else ops::status::write_sr<Profile::sh2>(ctx, value); }
    // Around the host's functions that run in its own floating point mode (host.hpp).
    template <class Call> void outside(Call&& call) const { leave_guest(ctx); call(*ctx.host); enter_guest(ctx); }

    // The instruction at `address`, valid or not.
    Instruction fetch(uint32_t address) const;
    // One that is no jump, `trapa` or `sleep`. `pc`: what it counts from when it counts from the program counter: its own address, or in a slot of the SH-2 the destination - 2.
    void execute(const Instruction& i, uint32_t pc) const;
};

bool run_integer(const Processor& p, const Instruction& i);                   // integer.cpp    moves between registers, arithmetic, logic, shifts, comparisons, products, steps of a division
bool run_memory(const Processor& p, const Instruction& i, uint32_t pc);       // memory.cpp     loads and stores of general registers, literals, mova, tas, mac, the forms with GBR, movca, pref, cache instructions
bool run_system(const Processor& p, const Instruction& i);                    // system.cpp     ldc, stc, lds, sts of everything but FPSCR and FPUL, clrt, sett, clrs, sets, clrmac, ldtlb, nop
bool run_fpu(const Processor& p, const Instruction& i);                       // fpu.cpp        every row with kFpu

// The time of `i` itself is paid already, that of the slot is not.
Went run_jump(const Processor& p, const Instruction& i);                      // control.cpp    every row with kBranch, with its slot
Went run_stop(const Processor& p, const Instruction& i);                      // control.cpp    trapa, sleep

}  // namespace nue::legacy::sh::interp
