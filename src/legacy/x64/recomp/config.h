// What nue_x64_recomp is asked to do: the command line and the optional TOML file.
//
//   nue_x64_recomp <image> --name <name> --out <folder> [--config file.toml] [--abi win64|sysv] [--jobs N] [--allow-unresolved] [--raw] [--fast]
//
// The same recompiler serves both consoles of the family; what differs between them is data: the format of the image, the unwind tables, the functions that
// never return, which segment register is the thread pointer. Every address in the file is an RVA, written in hexadecimal.
#pragma once
#include "../image/image.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nue::x64recomp {

struct ManualJumpTable {
    uint64_t jump = 0;               // the indirect jmp
    uint64_t table = 0;              // where the entries are
    uint32_t count = 0;
    uint32_t entry_bytes = 4;        // 1 (an index into a second table), 4 or 8
    std::string kind = "relative";   // relative (entry + table), image (entry + image base), absolute
};

struct Config {
    // ---- command line
    std::string image_path, name, out_dir, config_path;
    unsigned jobs = 1;
    bool abi_given = false;
    Abi abi = Abi::SysV;                         // default: Win64 for PE, SysV for ELF
    bool raw = false;                            // the image is a piece of code without a format (tests)
    bool allow_unresolved = false;               // write the code even with problems; each becomes a trap that names itself

    // ---- file
    std::vector<Extent> functions;               // starts the analysis would not find; end 0: not known
    std::vector<uint64_t> no_return;             // functions that never return, by RVA
    std::vector<std::string> no_return_names;    // and by import or export name; the tool has a list of its own per dialect
    std::vector<ManualJumpTable> jump_tables;
    std::vector<uint64_t> resume_points;         // more places a function can be entered at
    std::vector<std::string> setjmp_names;       // imports whose return is a resume point (setjmp, _setjmp, sigsetjmp)
    std::map<uint64_t, std::string> host_functions;      // replaced by the port: the table points at this extern symbol instead of the translation
    std::vector<uint64_t> plain_memory;          // functions whose guest accesses need no ordering on ARM (decompressors)
    std::vector<uint64_t> flags_cross_calls;     // functions that return a result in the flags, or expect one from their caller
    bool flags_dead_at_calls = true;
    uint64_t chunk_bytes = 0x20000;              // image bytes per generated file, so that a changed function rebuilds one file
    std::string emit_analysis_path;              // write what the analysis found (functions, tables) to this TOML file
    bool registers_in_locals = false;            // --fast: registers and flags live in C++ variables and go to the context where somebody else can see them
    bool exact_estimates = false;                // rcpps and rsqrtps as the console's processor computes them, where the tables are known
    bool comments = true;                        // one comment per instruction with its address and text
};

// recomp/config.cpp. False with `error` set; `usage` is the text to print with it. The command line names the file and wins over it.
bool parse_command_line(int argc, char** argv, Config& out, std::string& error);
bool read_config_file(const std::string& path, Config& out, std::string& error);
const char* usage();

}  // namespace nue::x64recomp
