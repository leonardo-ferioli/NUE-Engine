// The configuration of nue_ps2_vu_recomp: a TOML file. Paths are relative to it.
//
//   [main]
//   name = "game"                     # game.h, game.cpp, game_programs
//   prefix = "game_"                  # before the name of every function; <name>_ when it is not given
//   output = "generated"
//   programs = ["vu_programs"]        # folders of programs (include/nue_legacy/ps2/vu_recomp/programs.hpp); one may stand without brackets
//   files = 4                         # the functions in so many files
//   states = 16                       # limits of the translation (TranslateOptions)
//   waits = 4
//   nodes = 20000
//
//   [[scan]]                          # programs inside a file: MPG packets, sections .vutext
//   file = "game.elf"
//   unit = 1
//   starts = [0x0, 0x208]             # byte addresses, besides those of MSCAL and vcallms in the file
//   find_starts = true
//   save = "vu_programs"              # also writes them to this folder
//
//   [[program]]                       # something about one program: its name, or the beginning of it
//   name = "vu1_0040_0040_0123456789abcdef"
//   targets = [0x180]                 # places that its jumps through a register go to, besides those in its .targets
//   skip = true                       # it stays interpreted
#pragma once

#include "nue_legacy/ps2/vu_recomp/translate.hpp"

namespace nue::legacy::ps2::vu_recomp {

struct ScanFile { std::string file, save; ScanOptions options; };
struct ProgramNote { std::string name; std::vector<uint32_t> targets; bool skip = false; };
struct Config {
    std::string name, output;
    std::vector<std::string> programs;
    unsigned files = 1;
    TranslateOptions options;
    std::vector<ScanFile> scans;
    std::vector<ProgramNote> notes;
};

bool read_config(const std::string& path, Config& out, std::string& error);

}  // namespace nue::legacy::ps2::vu_recomp
