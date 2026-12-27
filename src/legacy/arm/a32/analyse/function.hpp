// What the analysis says about a program, and all that the emitter knows: which instructions make each function, and for every instruction that writes pc from a value,
// what that means there. The emitter decides nothing about control flow. README.md says how each idiom of a compiler is recognised.
#pragma once
#include "a32/instr.hpp"
#include "tool/unit.hpp"

#include <map>
#include <set>
#include <span>

namespace nue::legacy::arm::tool::a32 {

// The program's memory as the tools read it.
class Image {
public:
    explicit Image(const Program& program) : program_(program) {}
    bool code(uint32_t address) const;                                  // inside a segment that holds code, at bytes that are in the file
    bool constant(uint32_t address, uint32_t bytes) const;              // in the file, in a segment that nothing writes: a load can be done now
    uint32_t read(uint32_t address, uint32_t bytes) const;              // 1, 2 or 4; 0 outside the file
    Instr instruction(uint32_t key) const;                              // Op::Undefined outside the code
    const Program& program() const { return program_; }
private:
    const Program& program_;
};

enum class Way : uint8_t {
    Return,             // to the caller: bx lr, pop {.., pc}, mov pc, lr, and `pop {r3}; bx r3`
    Call,               // bl, blx, and what the ARMv4 does without them: mov lr, pc before a jump. The callee may be a function of this program, or nobody knows it
    Jump,               // elsewhere: a tail call through a register, or a place that the tool cannot name. At a Thumb bl: a far branch, whose return address nobody reads
    Switch,             // one of `targets`, which are in this function; anything else is a stop. At a bl or blx: the callee reads a table behind the call and comes back at
                        // one of them. They are landings then, so that a text that takes it for a call finds its way through the table of functions
    ExceptionReturn,    // movs pc, lr; ldm {.., pc}^; rfe
};
struct Site {
    Way way = Way::Jump;
    uint32_t target = kUnknown;         // the key, when it is known
    uint32_t back = 0;                  // Call: the key where the guest goes on
    std::vector<uint32_t> targets;      // Switch: keys, in the order of the table
};

struct CodeFunction {
    uint32_t key = 0;
    std::string name;
    std::map<uint32_t, Instr> code;     // by address
    std::map<uint32_t, Site> sites;     // by address: every instruction that writes pc from a value, and each branch or call to a constant outside the function
    std::set<uint32_t> landings;        // keys inside it where the guest can come back to when its host frame is gone
    uint32_t first() const { return code.empty() ? key & ~1u : code.begin()->first; }
    uint32_t end() const { return code.empty() ? key & ~1u : code.rbegin()->second.end(); }

    // ---- what else is known, for whoever can use it
    std::map<uint32_t, uint32_t> data;  // the literals it loads and the tables of its jumps: address, bytes
    bool guess = false;                 // no more than a pointer says that there is a function
    bool returns = true;                // false: nobody comes back from a call of it
    int8_t through = -1;                // it is `bx rN` and nothing else (__call_via_rN): a call of it is a call through that register
};

struct Analysis {
    std::map<uint32_t, CodeFunction> functions;                         // by key
    std::set<uint32_t> constants;                                       // literals that code loads: their addresses, as data
    std::set<uint32_t> returns_twice;                                   // functions that save where they were called from, for somebody to come back to: setjmp
    const CodeFunction* find(uint32_t key) const { const auto it = functions.find(key); return it == functions.end() ? nullptr : &it->second; }
};

// From the entries of the program and of the options to all that they reach. What does not make sense goes to unit.problems (proven code) or unit.notes (guesses).
// With options.out set, <name>.analysis.txt there says the same with a summary (report.cpp).
Analysis analyse(Unit& unit, const Image& image);

}  // namespace nue::legacy::arm::tool::a32
