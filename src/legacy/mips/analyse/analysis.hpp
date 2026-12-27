// What the analysis finds in a program before any code is written: where functions begin and end, which addresses inside them are jumped to, and the jump tables.
#pragma once

#include "config/config.hpp"
#include "decode/instruction.hpp"

namespace nue::legacy::mips::recomp {

struct JumpTable {
    uint32_t jump = 0;                        // address of the `jr`
    uint32_t table = 0;                       // of the table in memory; 0 when it came from the configuration
    std::vector<uint32_t> targets;            // addresses in the same function, each once, in the order they first appear
};

struct GuestFunction {
    uint32_t section = 0;                     // index in Program::sections
    uint32_t address = 0, size = 0;           // bytes, the last delay slot included
    std::string name;                         // "" when nobody named it: sub_XXXXXXXX
    std::set<uint32_t> labels;                // targets of branches and jump tables inside the function, and where control comes back to: after every call, syscall and break
    std::vector<JumpTable> tables;            // by the address of the jump
    bool leaves_by_pointer = false;           // has a `jr` that is neither a return nor a table that was found: a tail call through a pointer, or something to look at
    std::set<uint32_t> pointer_jumps;         // the addresses of those `jr`
    std::set<uint32_t> returns;               // `jr` through another register that holds the function's return address (move v1, ra ... jr v1): a return like `jr ra`
    std::vector<Range> unreached;             // parts between `address` and `address + size` that no path enters: a jump table, a literal, code after an endless loop. Not known to be instructions
};

// What the analysis promises to the emitter:
//   - control enters a function at `address`, at a label, and nowhere else. A branch, a jump or a table whose target is not in the same function goes to another function, which begins there;
//   - a function whose last instruction lets control go on continues in the function that begins at address + size;
//   - a linking branch (`bal`, `bltzal`, `bgezal`) or `jal` to a label of its own function that is not a function (bal to the instruction after its slot, to learn where the code is) is a jump that writes ra;
//   - an instruction in a delay slot belongs to the function of its branch. It is a label too when something jumps to it.

struct Analysis {
    std::vector<GuestFunction> functions;     // by section, then by address; they do not overlap
    std::map<uint32_t, std::vector<size_t>> by_address;       // several, when sections share addresses

    // The function that a direct call or jump at `from` (a function's index) to `address` means: in the same section first, then in the only section that is always there.
    // Null when nothing is there or it cannot be told which: the emitter then goes through the table.
    const GuestFunction* resolve(size_t from, uint32_t address) const;
};

// Functions from: the entry point, the configuration, function symbols, targets of `jal` (and `bal`), addresses in relocations and in lui/addiu pairs, pointers in data that land right after the end of a
// function, and what is left between them. Problems: a function that runs out of its section, a branch in a delay slot, an instruction the processor does not have.
Analysis analyse(const Program& program, const Config& config, Problems& problems);

// `analysis` of the configuration: the result as TOML.
bool write_analysis(const std::string& path, const Program& program, const Analysis& analysis);

}  // namespace nue::legacy::mips::recomp
