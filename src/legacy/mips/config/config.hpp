// The configuration of nue_mips_recomp, a TOML file. Relative paths are relative to that file. The same names as the Xbox 360 tool uses where they mean the same.
//
//   [main]
//   program = "game.nmp"                  what a console's loader tool wrote; or  elf = "game.elf"  with  profile = "vr4300"
//   output = "generated"                  folder
//   name = "game"                         files: <name>.h, <name>.0.cpp ..., <name>.module.cpp
//   prefix = ""                           put before every symbol. Two modules in one program (an overlay, the PlayStation 2's two processors) need different ones
//   runtime_header = "nue_legacy/ps1/bridge/recomp.h"      the console's; without it guest memory is flat (FlatMemory)
//   files = 1                             how many .cpp files the functions are spread over, by address
//   checked_returns = true                context.hpp: needed where the guest can leave a function other than by returning (PlayStation, PlayStation 2). Not for a program with code that can be loaded anywhere
//   checkpoints = true                    guest time is counted and interrupts can arrive inside loops (MIPS_CHECKPOINT)
//   allow_unresolved = false              true: what cannot be translated becomes a call that stops the program there; false: the tool fails and lists it
//   analysis = "analysis.toml"            optional: writes the functions and jump tables it found, in the form that this file takes, and as a comment what is worth a look (loads before an unknown target)
//
//   functions = [ { address = 0x80010000, size = 0x40, name = "main" }, ... ]      known functions. size 0 or absent: found by the analysis
//   not_code = [ { address = 0x80020000, size = 0x800 } ]                           data inside code sections
//   jump_tables = [ { jump = 0x80010040, targets = [0x80010100, ...] } ]
//   device_accesses = [ 0x80010080 ]                                                loads and stores to treat as a device's although their address is not known to be one
//   [host]                                a call to these addresses goes to the host: they become imports (library, name)
//   functions = [ { address = 0x80001234, name = "osCreateThread", library = "libultra" } ]
//   [[hook]]                              C++ put before an instruction
//   address = 0x80010020
//   text = "my_hook(ctx, base);"
#pragma once

#include "nue_legacy/mips/program.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace nue::legacy::mips::recomp {

struct KnownFunction { uint32_t address = 0, size = 0; std::string name; };
struct Range { uint32_t address = 0, size = 0; };

struct Config {
    std::string program, elf, output = "generated", name = "game", prefix, runtime_header, analysis;
    Profile profile = Profile::none;                       // only with `elf`
    unsigned files = 1;
    bool checked_returns = false, checkpoints = false, allow_unresolved = false;
    std::vector<KnownFunction> functions;
    std::vector<Range> not_code;
    std::map<uint32_t, std::vector<uint32_t>> jump_tables;  // by the address of the `jr`
    std::set<uint32_t> device_accesses;
    std::vector<ProgramImport> host_functions;
    std::map<uint32_t, std::string> hooks;
};

// False with a message (file, line and what is wrong).
bool read_config(const std::string& path, Config* out, std::string* error);
// Whether the configuration can be applied to this program: a processor that the tool translates, and nothing asked that the output cannot do. False with a message.
bool suits(const Config& config, const Program& program, std::string* error);

// What goes wrong while a program is translated. Each has the guest address it is about; the tool prints them all, then fails unless allow_unresolved.
struct Problem { uint32_t address = 0; std::string text; };
class Problems {
public:
    void add(uint32_t address, std::string text) { list_.push_back({address, std::move(text)}); }
    const std::vector<Problem>& list() const { return list_; }
private:
    std::vector<Problem> list_;
};

}  // namespace nue::legacy::mips::recomp
