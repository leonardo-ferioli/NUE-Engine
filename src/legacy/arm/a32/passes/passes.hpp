// What is worked out about a function between the analysis and its text, and on the text after it. README.md of emit/ says what each is for.
#pragma once
#include "a32/passes/flow.hpp"

namespace nue::legacy::arm::tool::a32 {

// ---- flags.cpp: who reads the flags
// What the whole program shows about a function: sets of kN, kZ, kC, kV.
struct FunctionFlags {
    uint32_t reads = kNZCV;             // that it may read before it has written them
    uint32_t passes = 0;                // that it may give back as it found them
    uint32_t returns = kNZCV;           // that somebody may read after it has returned
};
struct ProgramFlags {
    std::map<uint32_t, FunctionFlags> functions;                        // by key. A function that is not here reads all of them, and so does its caller
    FunctionFlags of(uint32_t key) const { const auto it = functions.find(key); return it == functions.end() ? FunctionFlags{} : it->second; }
};
ProgramFlags program_flags(const Analysis& analysis, const Image& image);

// For every instruction, by address, the flags that somebody may read after it: only those are written. For one that goes elsewhere: what is read there, a condition of
// its own not counted.
std::map<uint32_t, uint32_t> live_flags(const CodeFunction& function, const Analysis& analysis, const Image& image, const ProgramFlags& program);

// ---- regions.cpp: which memory a load or a store goes to, as far as the function shows it: the top byte of the address, or one of these
inline constexpr int kUnknownRegion = -1, kStackRegion = -2;
std::map<uint32_t, int> regions(const CodeFunction& function, const Image& image);

// ---- time.cpp: what an instruction costs, for safe_points = "blocks"
struct Costs {
    uint32_t fetch[2][2][256] = {};     // [Thumb][not in sequence][top byte of the address that the code runs at]
    uint32_t word[2][257] = {};         // a word of data: [not in sequence][top byte of its address, 256 when that is not known]
    uint32_t half[257] = {};            // a byte or a halfword
    uint32_t internal = 1;              // a cycle in which the processor uses no memory
    uint32_t multiply = 2;              // how many of those a multiplication takes: 1 to 4 on the ARM7TDMI, by the size of the multiplier
    uint32_t coprocessor = 1;           // the same for mrc and mcr
    uint32_t io_ends_block = 0;         // 1: a block ends before an access that is known to go to registers of the console, 2: or that may go there
    bool all_flags = false;             // every call and every return reads all flags: for a program that program_flags() gets wrong
};
Costs read_costs(Unit& unit);           // from options.cycles; a name that nothing has is a problem
struct Cost { uint32_t always = 0, when = 0; };                         // `when`: more, if the condition holds
Cost cost(const Instr& i, const Transfer& t, const Costs& costs, int region);

// ---- plan.cpp: everything that is decided about a function before a line of it is written
struct Step {                                                           // beside an instruction, in the order of the text
    bool label = false;                 // something in the function goes here
    bool poll = false;                  // time passes before it: `spent` cycles, those of the block that ends here
    uint32_t spent = 0;
    bool resume = false;                // a second label, after the poll: where the guest comes back to when it was away in it
    const Instr* compare = nullptr;     // its condition is written with the operands or the result of this instruction, which is the one before it
    uint32_t live = kNZCV;              // the flags that somebody reads after it
    uint32_t when = 0;                  // cycles more if its condition holds
    enum After : uint8_t { Nothing, Spend, Poll } after = Nothing;      // the block ends without a branch, because the next instruction can be reached from elsewhere
    uint32_t after_spent = 0;
};
struct Plan {
    std::map<uint32_t, Step> steps;     // by address
    std::set<uint32_t> landings;        // keys inside the function that are rows of the table
};
Plan plan(const Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function, const ProgramFlags& flags, const Costs& costs);

// Can the condition be written with what `before` compared or computed, in place of the flags? compare.cpp of emit/ writes it.
bool can_compare(const Instr& before, uint32_t cond);

// ---- locals.cpp
// options.registers_as_locals: guest registers in local variables between the places where the guest leaves the function. Works on the finished text. Its words for the
// context: c.r[0] to c.r[14], c.n, c.z, c.c, c.v, c.q, c.ge and c.tls; `switch (c.r[15]` at the head of a function with landings. Every other use of `c` is a macro of
// code.h or a call of run.hpp that sees all of it.
void registers_to_locals(const CodeFunction& function, std::string& text);

}  // namespace nue::legacy::arm::tool::a32
