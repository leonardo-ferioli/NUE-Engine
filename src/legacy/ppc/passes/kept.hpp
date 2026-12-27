// Which registers a function gives back as it found them, and by which instructions.
//
// By the calling convention every function gives back r14-r31, f14-f31, v20-v31 and CR2-CR4. A function whose registers are locals need not do anything for that: the
// context was never touched. So its saves and restores have no work left and can go. But not every function follows the convention. A piece of a function that
// the analysis took for one restores registers that somebody else saved, the compilers' helpers do nothing else, and hand-written code takes parameters in r31. So
// nothing is assumed about a function of this program: its instructions are followed, with what is known of the stack pointer, from the start to every end.
//
// What this finds for a register that belongs to the caller:
//   reads     an instruction, or a function that is called, uses the number the caller left there. A store to the function's own frame does not count
//   changes   at some end it is not certainly that number again
// With neither, the register is given back, and the stores and loads that did it are listed in `idle`.
#pragma once
#include "passes/registers.hpp"

#include <map>
#include <set>
#include <vector>

namespace nue::legacy::ppc::tool::passes {

struct Kept {
    Regs reads, changes;
    Regs given_back;                                        // neither read nor changed
    Regs saved;                                             // registers that some instruction saves or restores
    Regs idle_registers;                                    // of those, the ones given back whose saves and restores can be left out, every one of them
    std::set<std::pair<uint32_t, uint32_t>> idle;           // the instructions that do it: where in the function, and the instruction itself, which is another
                                                            // when a helper was called there
    std::map<uint32_t, std::vector<Insn>> helpers;          // by the address of the call or jump: the instructions of the helper up to its blr
};

// For every function, `wanted` being the registers of callers that the options make locals.
std::map<uint32_t, Kept> find_kept(const Unit& unit, const Regs& wanted);

// A compiler's helper that saves or restores registers and does nothing else, entered at `address`: its instructions without the blr. Empty: it is none.
std::vector<Insn> save_helper(const Unit& unit, uint32_t address);

// Whether nobody but the function itself can know an address in its frame: r1 is only the base of loads and stores, and is moved by constants.
bool private_frame(const Unit& unit, const Function& function);

}  // namespace nue::legacy::ppc::tool::passes
