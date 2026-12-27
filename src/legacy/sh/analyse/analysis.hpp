// What the analysis finds in a program before any code is written. Nothing in a flat image tells code from data: a function is followed by its literals, a jump by its table, and most calls go through a
// register that was loaded from a literal. So the analysis walks from what is known, instruction by instruction, and gives every halfword a role.
#pragma once

#include "config/config.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::sh::recomp {

struct JumpTable {
    uint32_t jump = 0;                        // address of the `braf` or `jmp`
    uint32_t table = 0;                       // of the table in memory; 0 when it came from the configuration, or when the code computes the target without one
    std::vector<uint32_t> targets;            // addresses in the same function, each once, in the order they first appear
};

struct Block { uint32_t address = 0, end = 0; };         // instructions one after the other: [address, end), the last delay slot included

// What is known of two bits of FPSCR where an instruction begins that depends on them (analyse/modes.hpp).
enum class Mode : uint8_t { unknown, clear, set };
struct FpuModes { Mode pr = Mode::unknown, sz = Mode::unknown; };

struct GuestFunction {
    uint32_t section = 0;                     // index in Program::sections
    uint32_t address = 0;                     // of its first instruction. Blocks may lie before it
    std::string name;                         // "" when nobody named it: sub_XXXXXXXX
    enum class Found : uint8_t { entry, known, call, tail, vector, pointer, scan } found = Found::known;      // how. The last two are guesses: dropped when they turn out not to be code
    // By address. Functions may share a tail, which is written in each. An instruction can be a delay slot in one block and the start of another: it is then written twice, and decoding goes on after it.
    std::vector<Block> blocks;
    // Targets of jumps inside the function, and every address where it can be entered: after each call, checkpoint, `sleep`, `trapa`, write of SR and, on the SH-4, `pref`.
    // A processor that was parked, or a task that waited, comes back with nothing but the address. FunctionTable::containing takes the last function that begins at or before it: so whatever function that is must
    // have the label. A block that lies before its function or behind the start of another one, and that this other one does not have as well, is a function of its own; jumps to it are tail calls.
    std::set<uint32_t> labels;
    std::vector<JumpTable> tables;
    std::map<uint32_t, uint32_t> targets;     // jumps and calls through a register whose value is known: by the address of the jump. Checked again when it runs (SH_CALL_EXPECTED)
    std::set<uint32_t> idle;                  // backward jumps of loops that only look at memory again (SH_IDLE)
    bool inner = false;                       // uses a store queue or the cache as memory: SH_INNER_LOAD, SH_INNER_STORE
    std::map<uint32_t, FpuModes> modes;       // SH-4: by the address of the instruction, where something is known. Absent: the code asks FPSCR when it runs
};

struct Analysis {
    std::vector<GuestFunction> functions;     // by section, then by address
    std::map<uint32_t, std::vector<size_t>> by_address;       // several, when sections share addresses
    std::set<std::pair<uint32_t, uint32_t>> changing_literals;                            // (section, address) of pool words that the program itself writes

    // By section, then by address, joined where they touch: the bytes that the translation is made from: every instruction, the literals that are taken as constants, jump tables; without the ranges that the
    // program calls ignored. The emitter writes them as CodeSection::checked.
    std::vector<std::vector<ProgramRange>> used;

    // The function that a call or jump at `from` (a function's index) to `address` means: in the same section first, then in the only resident one. Null when nothing is there or it cannot be told which: the
    // emitter then goes through the table.
    const GuestFunction* resolve(const Program& program, size_t from, uint32_t address) const;

    struct Coverage { uint32_t code = 0, literals = 0, tables = 0, unknown = 0; };       // bytes
    std::vector<Coverage> coverage;                                                       // by section
};

// Functions from: the entry point, the configuration, the program's list, calls that can be followed, the exception vectors when the value of VBR is seen, pointers in data and what is left between functions.
// Problems: a function that was named by somebody and does not decode, runs out of its section or into data; a delayed jump in a delay slot. What was only guessed is dropped without a word.
Analysis analyse(const Program& program, const Config& config, Problems& problems);

// `analysis` of the configuration: the result as TOML, in the form that the configuration takes.
bool write_analysis(const std::string& path, const Program& program, const Analysis& analysis);

}  // namespace nue::legacy::sh::recomp
