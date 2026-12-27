// What a translator of one group of instructions works with. The driver (emit/function.cpp) walks a function, writes labels, comments, delay slots and control flow, and gives every other instruction to
// the groups in turn (groups.hpp); a group writes the C++ statements of that one instruction, in the words of include/nue_legacy/mips/recomp.h, and says whether it knew it.
//
// Rules for the text a group writes:
//   - one or more complete statements, no labels, no `goto`, no `return`: the same text may be used in a delay slot;
//   - registers through gpr32 / gpr64 / write32 / write64, which know that $0 is a constant and never written;
//   - what an instruction does beyond one line of C++ is an inline function in include/nue_legacy/mips/ops/<group>.hpp, called by the text: division, conversions, unaligned
//     access, vectors. It lives in the namespace nue::legacy::mips::ops::<group>, and the text writes `ops::<group>::name(...)`, so that groups cannot collide. The interpreter (interp/) uses the same
//     functions, so each has its meaning written once. Which of these headers a processor's code includes: ops_headers() in groups.hpp;
//   - an instruction that raises (syscall, break, trap, overflow) uses the MIPS_ macro with unit.next().
#pragma once

#include "analyse/analysis.hpp"

#include <set>
#include <string>

namespace nue::legacy::mips::recomp {

class Constants;                                                 // flow_constants.hpp
class Layout;                                                    // out_layout.hpp

// What a load or store reaches, as far as it is known when the code is written.
enum class Place : uint8_t { anywhere, memory, device };
Place place_of(Profile profile, uint32_t address);               // flow_ranges.cpp: the map of the console with this processor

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

    // Expressions. gpr32(0) is "0u". The value of a write is an expression of the type named.
    static std::string gpr32(unsigned n) { return n ? "lo32(ctx.r[" + std::to_string(n) + "])" : "0u"; }              // uint32_t
    static std::string gpr32s(unsigned n) { return n ? "slo32(ctx.r[" + std::to_string(n) + "])" : "0"; }             // int32_t
    static std::string gpr64(unsigned n) { return n ? "lo64(ctx.r[" + std::to_string(n) + "])" : "0ull"; }            // uint64_t
    static std::string gpr64s(unsigned n) { return n ? "slo64(ctx.r[" + std::to_string(n) + "])" : "0ll"; }           // int64_t
    void write32(unsigned n, const std::string& value);          // set32: on a 64-bit processor the result is sign extended. n = 0: the value is evaluated for its effect only if it has a call
    void write64(unsigned n, const std::string& value);
    std::string address(const Instruction& i) const;             // rs + offset, as a uint32_t expression

    // Which form of load or store the instruction gets (memory.hpp): "MIPS_LOAD_U32", "MIPS_RAM_LOAD_U32" or "MIPS_DEVICE_LOAD(uint32_t, " ... ")" with the address in it.
    std::string load(const Instruction& i, unsigned bits) const;
    std::string store(const Instruction& i, unsigned bits, const std::string& value) const;
    // The configuration's `device_accesses` first, then an address that lui made in the same block, then sp and gp, which point at memory on all four consoles.
    Place where(const Instruction& i) const;

    // Set by the driver: where the program goes on after this instruction (after the branch, when the instruction sits in its delay slot).
    uint32_t next() const { return next_; }
    void set_next(uint32_t address) { next_ = address; next_text_.clear(); }
    // Load delay (R3000A): the register whose old value the present instruction must still read, or 0. The driver has put it in `late_`; gpr reads go through read32() where it matters.
    unsigned late_register = 0;
    std::string read32(unsigned n) const { return n && n == late_register ? "late_" : gpr32(n); }
    std::string read32s(unsigned n) const { return n && n == late_register ? "int32_t(late_)" : gpr32s(n); }

    // Also set by the driver.
    const Layout* layout = nullptr;                               // names, sections, relocations
    const Constants* constants = nullptr;                         // registers whose value is known here
    unsigned indent = 1;                                          // of line(), in steps of four spaces

    // An address of the function's own section as C++: a constant, or an expression when the section can be loaded anywhere. next_text() is next() written so, or the expression that the driver gave: in the slot
    // of a jump through a register nobody knows the number.
    std::string place(uint32_t address) const;
    std::string next_text() const { return next_text_.empty() ? place(next_) : next_text_; }
    void set_next_text(const std::string& expression) { next_text_ = expression; }
    // The whole address that this instruction holds one half of, when a loader changes it: the relocation is of type `half` (high16, low16) and names a section that can be loaded anywhere. "" otherwise.
    std::string relocated(const Instruction& i, RelocationType half) const;

private:
    std::string& out_;
    Problems& problems_;
    uint32_t next_ = 0;
    std::string next_text_;
};

}  // namespace nue::legacy::mips::recomp
