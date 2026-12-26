// The passes of the analysis. functions.cpp runs them; each has its file.
#pragma once
#include "recomp/unit.hpp"

#include "nue_legacy/x86/context.h"

#include <optional>

namespace nue::legacy::x86::tool {

// What is known of the program's code while functions are being found.
struct Discovery {
    enum Cover : uint8_t { Unknown, Begin, Inside, Data };          // of each byte of the code sections
    Unit& unit;
    std::unordered_map<const Section*, std::vector<uint8_t>> cover;
    std::map<uint32_t, Start> starts;
    std::vector<uint32_t> work;                                     // starts whose code was not followed yet

    explicit Discovery(Unit& u);
    Cover at(uint32_t address) const;
    void mark(uint32_t address, uint32_t bytes, Cover first, Cover rest);
    void add(uint32_t address, Start start);                        // a stronger reason replaces a weaker one. Not code, or data: ignored
    void follow();                                                  // everything in `work`, and what it reaches
};

// jump_tables.cpp    The jump at `i` through a table of addresses, when it is one. `before`: the instructions that lead to it, in order.
std::optional<JumpTable> find_jump_table(Unit& unit, const Insn& i, const std::vector<Insn>& before);
// seeds.cpp          Functions that only a pointer names: addresses in data and in immediates (Start::Pointer), code between functions (Start::Gap).
void seed_pointers(Discovery& found);
void seed_gaps(Discovery& found);
// exceptions.cpp     Scope tables of __try, FuncInfo of C++ try, calls of setjmp: adds the functions only they name, and fills unit.resume and Function::resume.
void find_resume_places(Discovery& found);
void assign_resume_places(Unit& unit);
// liveness.cpp       For each instruction of a function, the flags that something may read after it. Without options.live_flags: all of them.
struct FlagUse {
    std::unordered_map<uint32_t, uint32_t> needed;                  // by address
    uint32_t in = 0;                                                // read from ctx.eflags at entry
    uint32_t at(uint32_t address) const { const auto n = needed.find(address); return n == needed.end() ? uint32_t(X86_ARITHMETIC) : n->second; }
};
FlagUse find_flag_use(Unit& unit, const Function& function);
// report.cpp         options.report
bool write_report(const Unit& unit, std::string* error);

}  // namespace nue::legacy::x86::tool
