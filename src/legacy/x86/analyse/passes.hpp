// The passes of the analysis. functions.cpp runs them; each has its file. How they follow each other, and what counts as evidence, comes from `Analysis` of
// XboxXBERecomp (tools/recomp/analysis.cpp, commit 5698638aed5cdd76975d1d3071adb2d395d1a8e5, MIT: licenses/XboxXBERecomp-MIT.txt), adapted.
#pragma once
#include "recomp/unit.hpp"

#include "nue_legacy/x86/context.h"

#include <optional>
#include <unordered_set>

namespace nue::legacy::x86::tool {

// What is known of the program's code while functions are being found.
struct Discovery {
    enum Cover : uint8_t { Unknown, Begin, Inside, Data };          // of each byte of the code sections
    Unit& unit;
    std::unordered_map<const Section*, std::vector<uint8_t>>& cover;            // unit.cover
    std::map<uint32_t, Start> starts;
    std::vector<uint32_t> work;                                     // starts whose code was not followed yet

    explicit Discovery(Unit& u);
    Cover at(uint32_t address) const;                               // Data for what is in no code section
    void mark(uint32_t address, uint32_t bytes, Cover first, Cover rest);
    void add(uint32_t address, Start start);                        // a stronger reason replaces a weaker one. Not code, or data: ignored
    void follow();                                                  // everything in `work`, and what it reaches

    // ---- what following the code leaves for the other passes
    struct Arrival { uint32_t from; bool several; };                // the first instruction that jumps there, and whether there are others
    std::unordered_map<uint32_t, Arrival> arrivals;                 // by the place jumped to
    std::set<uint32_t> immediates;                                  // addresses of code in push and mov
    std::set<uint32_t> arrays;                                      // what `call [r * 4 + array]`, `call [variable]` and `jmp [variable]` go through
    std::set<uint32_t> read;                                        // addresses in code sections that instructions read or write: data
    std::unordered_set<uint32_t> tables;                            // where tables begin, by the look of the instructions that use them, followed or not
    bool is_code(uint32_t address) const;                           // an instruction can begin there: bytes of the file that are neither data nor inside another one
    std::vector<Insn> before(uint32_t address) const;               // the instructions that lead there, in the order in which they run: a few dozen at most
    void take(JumpTable table);                                     // its bytes are data, its targets are followed

private:
    static constexpr uint8_t kFollowed = 0x80, kLength = 0x0F;      // of steps_: the length of the instruction that goes on here is in the low bits
    std::unordered_map<const Section*, std::unique_ptr<uint8_t[]>> steps_;
    std::vector<uint32_t> places_;                                  // of code, to be followed
    std::vector<uint32_t> open_;                                    // jumps through tables that nothing bounds: read when everything else was followed
    uint8_t* step(uint32_t address) const;
    void run(uint32_t address);
    void arrive(uint32_t address, uint32_t from);
    void note(const Insn& i);
    bool goes_on(uint32_t breakpoint) const;
};

// jump_tables.cpp    The jump at `i` through a table of addresses, or into a run of one-byte instructions, when it is one. `before`: the instructions that lead to it, in
//                    order. Without `guess` only what they prove; with it, a table that nothing bounds goes on while its entries can be code. `old`: the same table as it
//                    was read before.
std::optional<JumpTable> find_jump_table(const Discovery& found, const Insn& i, const std::vector<Insn>& before, bool guess, const JumpTable* old = nullptr);
std::unordered_set<uint32_t> find_table_addresses(const Program& program);
void review_jump_tables(Discovery& found);                          // those whose bound something was found to go round
// seeds.cpp          Functions that only a pointer names: addresses in data and in immediates (Start::Pointer), code between functions (Start::Gap). At last the addresses
//                    that point into bytes nobody read, where nothing looks like a beginning.
void seed_pointers(Discovery& found);
void seed_gaps(Discovery& found);
void seed_late_pointers(Discovery& found);
// no_return.cpp      Functions whose every path ends in something that does not come back. True: there are new ones in unit.no_return, and what was followed behind the
//                    calls of them has to be forgotten.
bool find_no_return(const Discovery& found);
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
