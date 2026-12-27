// What a translator of one group of instructions works with. The driver (emit/function.cpp) walks a function, writes labels, comments, delay slots, checkpoints and control flow, and gives every other
// instruction to the groups in turn (groups.hpp); a group writes the C++ statements of that one instruction, in the words of include/nue_legacy/sh/recomp.h, and says whether it knew it.
//
// Rules for the text a group writes:
//   - one or more complete statements, no labels, no `goto`, no `return`: the same text may be used in a delay slot;
//   - names that a statement declares stay inside braces of its own;
//   - registers as ctx.r[n], ctx.fr[n] (bit patterns), ctx.t ...; the names in context.hpp;
//   - what an instruction does beyond one line of C++ is an inline function in include/nue_legacy/sh/ops/<group>.hpp, called by the text as `ops::<group>::name(...)`. The interpreter (interp/) uses the same
//     functions, so each has its meaning written once;
//   - `@-Rn`: compute the address, store the old Rm, then write Rn, so that n = m works. `@Rm+` with n = m: the loaded value stays.
#pragma once

#include "analyse/analysis.hpp"

namespace nue::legacy::sh::recomp {

using isa::Instruction;
using isa::Op;

class Unit {
public:
    Unit(const Program& program, const Config& config, const Analysis& analysis, size_t function, std::string& out, Problems& problems)
        : program(program), config(config), analysis(analysis), function(analysis.functions[function]), index(function), profile(program.profile), out_(out), problems_(problems) {}

    const Program& program;
    const Config& config;
    const Analysis& analysis;
    const GuestFunction& function;
    const size_t index;                                          // of `function` in the analysis
    const Profile profile;

    // One line of output, indented, printf format.
#if defined(__clang__) || defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    void line(const char* format, ...);
    void problem(const Instruction& i, const std::string& text) { problems_.add(i.address, text); }

    // Expressions of a load or store of 8, 16 or 32 bits, in the form this function needs (memory.hpp): SH_LOAD_U32(address) or SH_INNER_LOAD_U32(address). Loads give the unsigned number. An address that is a
    // constant needs no other form: Memory::direct is a constant expression, and the compiler leaves out the way that is not taken.
    std::string load(const std::string& address, unsigned bits) const;
    std::string store(const std::string& address, unsigned bits, const std::string& value) const;

    // mov.w and mov.l @(disp,PC): the value as an expression: a constant, or a read of memory when the program changes the pool. `slot_pc`: 0, or for a slot of the SH-2 the destination - 2 of its branch.
    std::string literal(const Instruction& i, uint32_t slot_pc) const;
    // The address that an instruction with @(disp,PC) names, as an expression.
    std::string pc_address(const Instruction& i) const;

    // What is known of FPSCR.PR and SZ where this instruction runs; unknown: write a test. In a delay slot too, by the address of the slot.
    FpuModes modes(const Instruction& i) const { const auto at = function.modes.find(i.address); return at == function.modes.end() ? FpuModes{} : at->second; }

    // Set by the driver: the address after this instruction (after the branch, when it sits in a delay slot), and the slot's program counter as `literal` wants it.
    uint32_t next = 0;
    uint32_t slot_pc = 0;
    // In the slot of a jump whose destination only the running code knows, on the SH-2: the variable that holds it. Then slot_pc is 0, and what is counted from the program counter is computed.
    std::string slot_target;

private:
    std::string& out_;
    Problems& problems_;
};

}  // namespace nue::legacy::sh::recomp
