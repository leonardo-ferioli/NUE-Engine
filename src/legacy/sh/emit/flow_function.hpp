// The driver of the emitter: one guest function as C++, in the shape that include/nue_legacy/sh/recomp.h describes. It walks the blocks in the order of their addresses, writes labels, time and control flow by itself, and
// gives every other instruction to the groups (translate).
//
//   function.cpp       the function: labels, blocks, one instruction after the other, what the switch at its end enters
//   flow_jump.cpp      jumps, calls, returns, delay slots, jump tables
//   flow_time.cpp      what code costs, and where it stops for the time
//   flow_text.cpp      statements put together
#pragma once

#include "emit/groups.hpp"
#include "emit/out_names.hpp"

namespace nue::legacy::sh::recomp {

// Statements, without indentation. One can be a block of several lines.
using Lines = std::vector<std::string>;

std::string hex(uint32_t v);                                     // 0x8C010012
std::string hex_u(uint32_t v);                                   // 0x8C010012u
void append(Lines& to, const Lines& more);
std::string in_braces(const Lines& lines);                       // { a; b; }, in one line when it is short

class FunctionWriter {
public:
    // `hooked`: gets the addresses of the configuration's hooks that found their instruction.
    FunctionWriter(const Program& program, const Config& config, const Analysis& analysis, const Names& names, size_t function, Problems& problems, std::set<uint32_t>& hooked)
        : program_(program), config_(config), analysis_(analysis), names_(names), index_(function), function_(analysis.functions[function]), problems_(problems), hooked_(hooked),
          unit_(program, config, analysis, function, buffer_, problems) {}
    FunctionWriter(const FunctionWriter&) = delete;
    FunctionWriter& operator=(const FunctionWriter&) = delete;

    std::string write();

private:
    // ---- function.cpp
    Instruction at(uint32_t address) const;
    void look();
    void aim(uint32_t from, uint32_t to);
    void label(uint32_t address);
    void block(const Block& b, const Block* next);
    void instruction(const Instruction& i);
    void put(const Instruction& i, const Lines& lines);
    Lines hook(uint32_t address);
    Lines translated(const Instruction& i);                      // by the groups, with what a write of SR asks for in a delay slot

    // ---- flow_jump.cpp
    Lines jump(const Instruction& i);                            // any instruction that may go elsewhere
    Lines conditional(const Instruction& i);
    Lines call(const Instruction& i);
    Lines through_register(const Instruction& i);
    Lines leave(const Instruction& i);
    Lines table(const Instruction& i, const JumpTable& t);
    // The instruction in the slot of `i`. `destination`: where the jump goes, or 0 when the variable `target` has it.
    Lines slot(const Instruction& i, uint32_t destination);
    bool sleeps_in_slot(const Instruction& i) const { return i.is(isa::kDelayed) && at(i.address + 2).op == Op::sleep; }
    Lines sleep_before(const std::string& destination);
    Lines go(uint32_t from, uint32_t to);                        // to an address that is known: a label, another function, or where there is no code
    Lines stop(uint32_t address, const std::string& why);
    const std::string* function_at(uint32_t address) const;      // its symbol, or null: through the table
    const JumpTable* table_of(uint32_t jump) const;

    // ---- flow_time.cpp
    void charge(const Instruction& i);
    void spend(Lines& lines) const;                              // the time since the last label or call
    Lines back(uint32_t from, uint32_t to) const;                // before a jump to a label behind
    Lines stops_after(const Instruction& i);                     // trapa, sleep, pref, a write of SR

    const Program& program_;
    const Config& config_;
    const Analysis& analysis_;
    const Names& names_;
    const size_t index_;
    const GuestFunction& function_;
    Problems& problems_;
    std::set<uint32_t>& hooked_;
    std::string out_, buffer_;
    Unit unit_;                                                  // writes in buffer_
    std::set<uint32_t> starts_, labels_;
    bool passes_time_ = false;                                   // it calls, loops or goes on in another function: it looks at the time when it begins
    uint32_t pending_ = 0;                                       // cycles of the code since the last place that charged them
};

}  // namespace nue::legacy::sh::recomp
