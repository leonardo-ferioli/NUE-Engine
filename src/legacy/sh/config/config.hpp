// The configuration of nue_sh_recomp, a TOML file. Relative paths are relative to that file. Names are the ones of the other recompilers of NUE where they mean the same.
//
//   [main]
//   program = "game.nshp"                 what a console's loader tool wrote; or `profile` and one or more [[section]]
//   profile = "sh4"                       only without `program`: "sh2" or "sh4"
//   entry = 0x8C010000                    only without `program`
//   output = "generated"                  folder
//   name = "game"                         files: <name>.h, <name>.0.cpp ..., <name>.module.cpp
//   prefix = ""                           put before every symbol. Two modules in one program need different ones
//   runtime_header = "nue_legacy/dreamcast/bridge/recomp.h"      the console's; without it guest memory is flat, in the processor's byte order (FlatMemory, FlatBigEndianMemory)
//   files = 1                             how many .cpp files the functions of a section are spread over, by address
//   checkpoints = true                    guest time is counted and interrupts can arrive inside loops (SH_CHECKPOINT)
//   allow_unresolved = false              true: what cannot be translated becomes a call that stops the program there; false: the tool fails and lists it
//   analysis = "analysis.toml"            optional: writes the functions and jump tables it found, in the form that this file takes
//   seeds = "seeds.txt"                   optional: addresses of functions, "XXXXXXXX" or "<section> XXXXXXXX", one on each line. A program that stopped at code nobody translated adds a line and is made again
//
//   [[section]]                           a flat image, when there is no program file; or more about a section of it, by name
//   name = "main"
//   file = "1ST_READ.BIN"
//   address = 0x8C010000
//   resident = true
//   code = true
//   hash = "0123456789abcdef"             optional: refuse other bytes (code_hash, module.hpp)
//   functions = [ { address = 0x8C010040, size = 0x40, name = "main" }, ... ]      known functions; size 0 or absent: found by the analysis
//   not_code = [ { address = 0x8C020000, size = 0x800 } ]
//   ignored = [ { address = 0x8C010100, size = 4 } ]                                bytes of code that the program changes before they run: not looked at to tell which program is in memory (CodeSection::checked)
//   changing_literals = [ 0x8C010100 ]    pool words that the program writes: read when the code runs, not taken as constants. `literals_change = true`: all of them
//   jump_tables = [ { jump = 0x8C010040, targets = [0x8C010100, ...] } ]
//
//   [[copy]]                              code that the game copies and runs somewhere else: translated a second time at that address, as a section of its own that is registered when its bytes arrive there
//   name = "exceptions"                   without one: copy_8C00F500
//   from = 0x8C198140                     its first instruction
//   to = 0x8C00F500
//   size = 0x34
//                                         What the tables of the sections say about these bytes (functions, not_code, ignored, changing_literals, jump_tables) holds at their new place as well, and a [[section]] with the
//                                         copy's name can say more. A program that writes in the code before it copies it needs that: the bytes that arrive are not those of the file.
//
//   [[hook]]                              C++ put before an instruction
//   address = 0x8C010020
//   text = "my_hook(ctx, base);"          what it calls is declared in the runtime header. The statement is in braces of its own; before the instruction in a delay slot it runs after the jump was decided
#pragma once

#include "nue_legacy/sh/program.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace nue::legacy::sh::recomp {

struct KnownFunction { uint32_t address = 0, size = 0; std::string name; };

struct SectionConfig {
    std::string name, file, hash;
    uint32_t address = 0;
    bool resident = false, code = true, literals_change = false;
    bool says_resident = false, says_code = false;                  // the two are in the file: they win over what the program says about a section that it has
    std::vector<KnownFunction> functions;
    std::vector<ProgramRange> not_code, ignored;
    std::set<uint32_t> changing_literals;
    std::map<uint32_t, std::vector<uint32_t>> jump_tables;          // by the address of the jump
};
struct Copy { std::string name; uint32_t from = 0, to = 0, size = 0; };

struct Config {
    std::string program, output = "generated", name = "game", prefix, runtime_header, analysis, seeds;
    Profile profile = Profile::none;
    uint32_t entry = 0;
    unsigned files = 1;
    bool checkpoints = false, allow_unresolved = false;
    std::vector<SectionConfig> sections;
    std::vector<Copy> copies;
    std::map<uint32_t, std::string> hooks;

    const SectionConfig* section(const std::string& name) const;    // null when the file says nothing about it
};

// Gives every copy a SectionConfig, with what the others say about the bytes it is made from, at their new addresses. read_config has done it (config_copies.cpp).
void describe_copies(Config* config);

// False with a message (file, line and what is wrong).
bool read_config(const std::string& path, Config* out, std::string* error);
// The program that the configuration means: loads `program` or the files of the sections, adds the copies as sections, the seeds and the known functions. False with a message.
bool read_program(const Config& config, Program* out, std::string* error);

// What goes wrong while a program is translated. Each has the guest address it is about; the tool prints them all, then fails unless allow_unresolved.
struct Problem { uint32_t address = 0; std::string text; };
class Problems {
public:
    void add(uint32_t address, std::string text) { list_.push_back({address, std::move(text)}); }
    const std::vector<Problem>& list() const { return list_; }
private:
    std::vector<Problem> list_;
};

}  // namespace nue::legacy::sh::recomp
