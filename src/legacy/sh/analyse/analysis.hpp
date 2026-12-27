// What the analysis finds in a program before any code is written. Nothing in a flat image tells code from data: a function is followed by its literals, a jump by its table, and most calls go through a
// register that was loaded from a literal. So the analysis walks from what is known, instruction by instruction, and gives every halfword a role.
#pragma once

#include "config/config.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::sh::recomp {

// `address` as the code of a section is known by: the same place seen through another view of the memory (0x0C010000 and 0xAC010000 for 0x8C010000) gives the address inside the section. What the section does not
// hold comes back as it is.
uint32_t code_address(const Program& program, uint32_t section, uint32_t address);

struct JumpTable {
    uint32_t jump = 0;                        // address of the `braf` or `jmp`
    uint32_t table = 0;                       // of the table in memory; 0 when only the configuration knows it, when the code computes the target without one, or when several switches share the jump
    std::vector<uint32_t> targets;            // addresses in the same function, each once, in the order they first appear
    std::vector<uint32_t> outside;            // targets that are functions of their own. For them the jump is an ordinary one, as for anything that is not in `targets` (SH_SWITCH_MISS)
    uint32_t view = 0;                        // the entries name the code through another view of the memory: the register holds target + view. 0 nearly always
    bool open = false;                        // nobody knows where this jump goes, only that it stays in the function: `targets` are all of its instructions
};

// Instructions one after the other: [address, end), the last delay slot included. When the last one is not a jump that always leaves, the program goes on at `end`: at a label of the same function when `end` is in
// another of its blocks (a delay slot that is also a start falls into the middle of the block that has it as a slot), at the function that begins there (a tail call), or at one of GuestFunction::nowhere.
struct Block { uint32_t address = 0, end = 0; };

// What is known of two bits of FPSCR where an instruction begins that depends on them (analyse/modes.hpp).
enum class Mode : uint8_t { unknown, clear, set };
struct FpuModes { Mode pr = Mode::unknown, sz = Mode::unknown; };

struct GuestFunction {
    uint32_t section = 0;                     // index in Program::sections
    uint32_t address = 0;                     // of its first instruction. Blocks may lie before it
    std::string name;                         // "" when nobody named it: sub_XXXXXXXX
    enum class Found : uint8_t { entry, known, call, tail, vector, pointer, scan } found = Found::known;      // how. The last two are guesses: dropped when they turn out not to be code
    // By address. Functions may share a tail, which is written in each. An instruction can be a delay slot in one block and the start of another: it is then written twice, and decoding goes on after it.
    std::vector<Block> blocks;                // empty: never. A function that does not even begin with an instruction is a problem, and is not here
    // Targets of jumps inside the function, and every address where it can be entered: after each call, checkpoint, `sleep`, `trapa`, write of SR and, on the SH-4, `pref`.
    // A processor that was parked, or a task that waited, comes back with nothing but the address. FunctionTable::containing takes the last function that begins at or before it: so whatever function that is must
    // have the label. A block that lies before its function or behind the start of another one, and that this other one does not have as well, is a function of its own; jumps to it are tail calls.
    // The function's own address is among them when something jumps back to it, or when a block lies before it.
    std::set<uint32_t> labels;
    std::vector<JumpTable> tables;
    // Jumps and calls through a register whose value is known: by the address of the jump. Checked again when it runs (SH_CALL_EXPECTED). For `braf` and `bsrf` the address they go to. It is the value as the register
    // has it, so that the check holds; code_address() and Analysis::resolve() know what code that is when it goes through another view of the memory (cache routines jump to 0xAC... on the Dreamcast, 0x26... on
    // the Saturn). A jump whose code_address is in `labels` stays inside the function.
    std::map<uint32_t, uint32_t> targets;
    std::set<uint32_t> idle;                  // backward jumps of loops that only look at memory again (SH_IDLE)
    // The same, when the addresses that the loop looks at are not known here: it is idle if every one of them is main memory, which only the running code can tell. The registers do not change in the loop.
    struct Look { uint8_t reg = 0; uint32_t offset = 0; };                    // ctx.r[reg] + offset; reg 16: GBR
    std::map<uint32_t, std::vector<Look>> idle_if;
    // Addresses that the function goes on at where there is no code: behind a call that does not come back (the compiler puts data there), which is no mistake, or where something that was named runs into data, which
    // is among the problems already. The code stops there (SH_UNIMPLEMENTED), also when it is a jump that leads there.
    std::set<uint32_t> nowhere;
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
    // emitter then goes through the table. `address` may be in another view of the memory (code_address).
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
