// The ways through a vertex program. Its branches go to any slot; SPIR-V has choices, loops and functions. What compilers write (forward branches over a part, loops with
// their exits, subroutines) is found again as such. A program with anything else becomes a switch over its straight stretches inside a loop, with a stack of its own.
#pragma once
#include "shaders/isa/vertex.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::ps3::rsx::shaders::vertex {

struct Program {
    uint32_t first = 0, start = 0;                    // slots
    std::vector<Instruction> code;
    uint32_t end() const { return first + uint32_t(code.size()); }
    bool has(uint32_t slot) const { return slot >= first && slot < end(); }
    const Instruction& at(uint32_t slot) const { return code[slot - first]; }
};

struct Node;
using Body = std::vector<Node>;
struct Node {
    // Straight: the operations of the slots [from, to), whatever branches they hold. The others are the branch of slot `from`, with its operations:
    // Choice: `stay` is carried out when it is not taken, `leave` when it is. Finish: the program or routine ends after slot `from`; it has nothing to decide.
    enum class What : uint8_t { Straight, Choice, Loop, Break, Continue, Return, Call, Finish };
    What what = What::Straight;
    uint32_t from = 0, to = 0;                        // Call: `to` is the slot of the routine
    Body stay, leave;                                 // Loop: `stay` is its body
};
struct Routine { uint32_t entry = 0; Body body; };

struct Plan {
    bool structured = false;
    std::vector<Routine> routines;                    // the first is the program; none calls itself, directly or by another
    std::vector<uint32_t> stretches;                  // not structured: the slots at which one begins, in order
};
// False: the program goes to a slot that it does not have.
bool plan(const Program& program, Plan& to, std::string& error);

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
