// One program on its way through the recompiler: what the loader said, what the configuration asks, what the analysis found. The parts of the tool meet here:
//
//   config.cpp       TOML -> Options                        analyse/   Program -> functions, jump tables
//   relocatable.cpp  a private place for each section of a program that has no addresses of its own
//   settle.cpp       what the configuration says about functions, laid over what the analysis found
//   translate.cpp    a function -> C++, one instruction at a time, by the groups listed in emitter.hpp
//   passes/          the text of a function -> better text     output.cpp   files
#pragma once
#include "isa/isa.hpp"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nue::legacy::ppc::tool {

struct JumpTable {
    uint32_t at = 0;                            // the bctr
    uint32_t reg = 32;                          // the register that holds the index; 32: switch over the address in CTR
    std::vector<uint32_t> labels;               // by index, or every possible address
};

struct Options {
    std::filesystem::path program, out;         // folders
    uint32_t files = 1;                         // the code goes into <name>.0.cpp ... <name>.<files - 1>.cpp, cut by address
    bool comments = false;                      // the guest's instruction above each line
    bool allow_unresolved = false;              // problems are warnings, and the code stops at each when it gets there
    // what the console needs (its bridge's README says which)
    uint32_t slow_above = 0;                    // accesses at or above this address go to hooks->load / store
    uint32_t gather_pipe = 0;                   // the address of the write-gather pipe: stores proved to go there become PPC_PIPE_*
    bool poll_loops = false;                    // PPC_LOOP() before backward branches
    bool enter_hook = false;                    // PPC_ENTER() in every function
    bool ordered_memory = false, hardware_fences = false;
    std::set<uint32_t> host_functions;          // replaced by the port: always called through the table, never translated
    std::set<uint32_t> flat_functions;          // translated so that LR and CTR may lead to any place in them
    std::set<uint32_t> save_context, restore_context;   // calls that return twice (setjmp, OSSaveContext) and those that go back there
    uint32_t restgpr_14 = 0, savegpr_14 = 0, restfpr_14 = 0, savefpr_14 = 0, restvr_20 = 0, savevr_20 = 0;      // 0: found by their code, or absent
    std::map<uint32_t, uint32_t> functions;     // address -> size: what the analysis must take as given
    std::map<uint32_t, std::set<uint32_t>> entries;     // of a flat function: places inside that something enters
    std::map<uint32_t, JumpTable> jump_tables;
    // speed and exactness
    bool static_gqr = true;                     // a GQR nobody writes keeps the value the system gives it (gqr[])
    uint32_t gqr[8] = {0, 0, 0x00040004, 0x00050005, 0x00060006, 0x00070007, 0, 0};
    bool fused_madd = true, exact_estimates = true, exact_single = false, skip_flush_mode = false;
    bool volatile_as_local = false, non_volatile_as_local = false, cr_as_local = false, xer_as_local = false, ctr_as_local = false, elide_return_lr = false;
};
bool read_options(const std::filesystem::path& toml, Options& options, std::string* error);

struct Function {
    uint32_t address = 0, size = 0;
    std::string name;                           // of the generated function: <program>_<address in hexadecimal>
    bool flat = false;
    std::set<uint32_t> entries;                 // flat: places inside that something outside may enter
    bool saves = false;                         // calls a function of Options::save_context: every register has to be in the context there
};

struct Unit {
    Program program;
    const Profile* cpu = nullptr;
    Options options;
    std::map<uint32_t, Function> functions;     // by address; they do not overlap
    std::map<uint32_t, JumpTable> jump_tables;  // by the address of the bctr
    std::unordered_map<uint32_t, const Import*> imports;        // by address
    std::unordered_map<uint32_t, const Target*> targets;        // by the address of the word: relocated branches (R_PPC_REL24, REL14)
    std::unordered_map<uint32_t, const Target*> immediates;     // relocatable programs: 16-bit halves of addresses that are known when the game has linked the module.
                                                                // Section and offset are the program's own, as Emitter::immediate() needs them
    std::unordered_set<uint32_t> pipe_stores;   // analysis: stores whose address is proved to be options.gather_pipe
    bool gqr_known[8] = {};                     // analysis: no instruction writes this GQR, so options.gqr[n] is its value
    std::vector<std::string> problems;          // what cannot be translated faithfully: the tool fails unless allow_unresolved
    uint64_t hash = 0;                          // code_hash() of the program as the loader wrote it
    // Relocatable programs. In here each section has a place of its own, section_place(number), and the image is linked there: words of data and immediates hold
    // these addresses, so an analysis sees a program like any other. The generated code never does: place() and Emitter::immediate() give it the address of the
    // running game.
    std::unordered_set<uint32_t> outside;       // code of the game itself that the program branches to: always through the table
    std::unordered_set<uint32_t> linked;        // instructions whose target only the game's linker knows (kPpcLinked)
    std::set<uint32_t> returning_twice;         // settle_functions: Options::save_context, and the functions that only go there

    void problem(std::string text) { problems.push_back(std::move(text)); }
    bool word(uint32_t address, uint32_t& value) const;         // a big-endian word of the image
    Insn insn(uint32_t address) const;                          // invalid outside the image
    bool executable(uint32_t address) const;
    const Function* function_at(uint32_t address) const;        // starts there
    const Function* function_around(uint32_t address) const;    // contains it
    // Where a branch goes, after relocations. 0 for one of `linked`.
    uint32_t branch_target(const Insn& i) const { const auto t = targets.find(i.address); return t == targets.end() ? i.target() : t->second->target; }
    // A call to this address goes through the table at run time.
    bool external(uint32_t address) const { return imports.contains(address) || options.host_functions.contains(address) || outside.contains(address); }
    // An address of this program as the generated code writes it: a number, or, in a relocatable program, `(<name>_bases[2] + 0x10u)`.
    std::string place(uint32_t address) const;
    uint32_t section_of(uint32_t address) const;                // the number of the section it is in, or that it ends; sections.size(): none
};

inline constexpr uint32_t kSectionBits = 24;
constexpr uint32_t section_place(uint32_t section) { return (section + 1) << kSectionBits; }     // of a relocatable program: 0x02000010 is section 1, offset 0x10

bool open_program(Unit& unit, std::string* error);      // reads options.program and fills cpu, hash, imports, targets
bool place_sections(Unit& unit, std::string* error);    // a relocatable program gets addresses, and the image is linked to them
void find_functions(Unit& unit);                        // analyse/: functions, jump tables, what is constant
void settle_functions(Unit& unit);                      // write_files does it: options.functions of flat functions, entries, the save helpers, branches into the middle
using Texts = std::map<uint32_t, std::string>;          // the C++ of every function, by address
void improve(Unit& unit, Texts& texts);                 // passes/: registers into locals and the rest, as the options ask
bool write_files(Unit& unit, std::string* error);       // translates everything into options.out. Files that would not change are left alone

}  // namespace nue::legacy::ppc::tool
