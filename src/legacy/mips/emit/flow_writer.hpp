// Writes one guest function as C++: the driver of the emitter. It walks the instructions, gives the ordinary ones to the groups (groups.hpp), and does itself what lies between them:
//   function.cpp   the walk: labels, comments, hooks, the head and the end of a function, what it costs in guest time
//   control.cpp    branches, jumps, calls, jump tables: cpu_mips.md 4.1 as code
//   delay.cpp      delay slots, and the load delay of the R3000A
//
// The text is made in passes. A jump, a call or a copy asks for the label it goes to (want), and when that label was not there from the start, the function is written once more with it.
#pragma once

#include "emit/flow_constants.hpp"
#include "emit/groups.hpp"
#include "emit/out_layout.hpp"

#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::mips::recomp {

class FunctionWriter {
public:
    FunctionWriter(const Layout& layout, size_t function, Problems& problems);

    // Both definitions: the weak function that a port may replace, and what the guest's code does (<name>_original).
    std::string write();
    // Loads in the delay slot of a jump whose target is not known, or reads the register: the value arrives one instruction early there (delay.cpp).
    const std::vector<uint32_t>& early_loads() const { return early_; }

private:
    // Where a step leaves the walk: the next address, the register whose old value the instruction there still has to read (it is in late_; 0: none), and whether the step was a jump or branch.
    struct Flow { uint32_t next = 0; unsigned late = 0; bool transfer = false; };

    // ---- function.cpp
    void body();
    void copies();
    void run_on();                                                       // the end of the function, when control gets there
    void label(uint32_t at);
    void want(uint32_t at, bool jumps_there = false);
    Flow step(uint32_t at, unsigned late);                               // one instruction, or a jump with its delay slot
    void one(const Instruction& i);                                      // one ordinary instruction, with its hook and its comment
    void comment(size_t from, const Instruction& i);
    void hook(const Instruction& i);
    void charge(unsigned cost);
    unsigned cost_of(uint32_t at) const;                                 // the instruction, and its delay slot
    unsigned piece(uint32_t at) const;                                   // what runs from here in one go: up to a jump or a label
    bool nothing_at(uint32_t at) const;                                  // the analysis says that no path enters this place
    bool inside(uint32_t address) const { return address - begin_ < end_ - begin_; }
    const Instruction& code(uint32_t address) const { return code_[(address - begin_) / 4]; }
    std::string place(uint32_t address) const { return layout_.place(function_.section, address); }

    // ---- control.cpp
    Flow transfer(const Instruction& i, unsigned late);
    Flow branch(const Instruction& i, unsigned late);                    // b, b<condition> and their likely forms, j
    Flow link(const Instruction& i, unsigned late);                      // jal, b<condition>al
    Flow pointer(const Instruction& i, unsigned late);                   // jr, jalr
    Flow branch_in_slot(const Instruction& i, const Instruction& second, unsigned late);
    std::string condition(const Instruction& i, unsigned late);          // "true" and "false" when there is nothing to decide
    std::string leave(uint32_t from, uint32_t target, const Instruction* i, unsigned loaded);      // one statement that goes on at `target`. loaded: the register of a load in the slot, its old value in old_
    std::string call(const Instruction& i, uint32_t target, uint32_t back);
    std::string handing_over(const std::string& statement) const;        // with the time spent so far, when it is counted
    void jump_table(const JumpTable& table, unsigned loaded);
    enum class Loop : uint8_t { no, endless, idle };                     // a jump backwards that is always taken, out of a loop with no other way out; idle: with nothing in it either
    Loop loop(const Instruction& i) const;
    void set_link(unsigned reg, uint32_t back);

    // ---- delay.cpp
    void slot(uint32_t at, uint32_t next, const char* where = nullptr);  // the instruction after the jump at `at`; next: where the program goes on after it; where: the same as C++, when the number is not known
    const Instruction* slot_of(uint32_t at) const { return at + 4 < end_ ? &code(at + 4) : nullptr; }
    static bool may_leave(const Instruction& i);                         // its text hands control to the host, which may send it elsewhere
    static bool leaves_alone(const Instruction& i, unsigned reg);        // certainly does not write the register, nor hand control to the host
    static unsigned loaded_by(const Instruction& i);                     // the register that a load writes late; 0
    bool reads_old(uint32_t at, unsigned reg) const;                     // the instruction at `at` runs right after a load of `reg`: does it, or one after it, still see the old value?
    void early(uint32_t load, uint32_t target, const Instruction* i, unsigned reg);                // a load in a slot, control goes to another function
    void keep_old(unsigned reg);
    std::string late_label(uint32_t at, unsigned reg);                   // of the copy of the instruction at `at` that reads the old value of `reg`
    void go_on(const Flow& f);                                           // from a copy back to the walk

    const Layout& layout_;
    const GuestFunction& function_;
    const size_t index_;
    Problems& problems_;
    const bool checked_, counts_;
    const uint32_t begin_, end_;
    std::vector<Instruction> code_;
    std::set<uint32_t> labels_, entered_;                                // what gets a label, and which of them a jump of this function goes to. They grow from pass to pass
    bool grew_ = false;

    // of one pass
    std::string text_;
    Problems found_;
    std::optional<Unit> unit_;
    Constants constants_;
    bool reachable_ = true;                                              // control can come here from above
    bool uses_late_ = false, goes_elsewhere_ = false;                    // needs the variable late_; loops, calls or jumps to other functions: gets a checkpoint at its start
    std::vector<std::pair<uint32_t, unsigned>> copies_;                  // see late_label
    std::vector<uint32_t> early_;
};

}  // namespace nue::legacy::mips::recomp
