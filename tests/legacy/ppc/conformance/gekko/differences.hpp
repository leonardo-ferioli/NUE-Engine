// Where the recompiled code and pureikyubu's interpreter do not agree, and why that is accepted. An entry excuses nothing by itself: it says what the instruction does
// according to the architecture, or to what was measured on a console, and the recompiled code has to do that.
#pragma once
#include "conformance/gekko/state.hpp"
#include "float/reference.hpp"
#include "isa/isa.hpp"

#include <span>

namespace nue::legacy::ppc::test {

struct Seen {
    const tool::Insn& i;
    const State& before;                                                // what the instruction was given
    const State& reference;                                             // what the interpreter made of it
    uint32_t next;                                                      // where the interpreter goes on
    uint32_t ea;                                                        // the address it reaches
    bool exact;                                                         // the option exact_single
};
struct Definition {
    State after;                                                        // begins as the interpreter's
    uint8_t* memory;                                                    // begins as it was before the instruction
    Match match[2] = {Match::Bits, Match::Bits};                        // how the halves of the register it writes are to be compared
};
struct Difference {
    const char* instructions;
    const char* why;
    bool exact_only;                                                    // without exact_single it need not turn up
    bool (*applies)(const Seen&);
    bool (*define)(const Seen&, Definition&);                           // false: this case has no definition here
    int count;
};
std::span<Difference> accepted_differences();

}  // namespace nue::legacy::ppc::test
