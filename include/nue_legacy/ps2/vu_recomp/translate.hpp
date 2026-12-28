// The translator: a program of a vector unit in, the text of a C++ function out. nue_ps2_vu_recomp is this with a configuration file around it.
//
//   std::vector<ProgramCode> programs;
//   read_programs("vu_programs", programs, error);
//   std::vector<Translation> made;
//   for (const ProgramCode& p : programs) made.push_back(translate(p, {.prefix = "game_"}));
//   write_files("generated", output(made, "game"), error);
//
// and in the port:
//   #include "game.h"
//   vu1.add_natives(game_programs);
#pragma once

#include "nue_legacy/ps2/vu_recomp/programs.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::ps2::vu_recomp {

struct TranslateOptions {
    std::string prefix;                                          // before the name of every function
    unsigned states = 16;                                        // how often one place is translated, for as many states of the pipelines. Beyond it the program leaves the translation (run_on)
    unsigned waits = 4;                                          // behind one XGKICK: for how many lengths of the wait for the packet before
    unsigned nodes = 20000;                                      // instructions of one function, each counted as often as it is translated
};

struct Translation {
    std::string name, function;                                  // of the program, of the function
    unsigned unit = 1;
    uint32_t start = 0, begin = 0, bytes = 0;                    // what of the code memory was translated: from the lowest place that can be reached to the highest
    uint64_t hash = 0;                                           // of that
    std::string text;                                            // empty when there is no code at the start
    unsigned pairs = 0, nodes = 0, blocks = 0;                   // places in the code, how often they were translated in all, pieces without a branch
    // Where the program can leave its translation, and is interpreted from there on
    unsigned open_jumps = 0;                                     // through a register that nobody knows everything about
    unsigned missing = 0;                                        // to code that the file does not have
    unsigned over = 0;                                           // because of the numbers in TranslateOptions
    std::vector<std::string> notes;                              // for whoever ran the tool: words that are no instruction, and the three above, with their addresses
};
Translation translate(const ProgramCode& program, const TranslateOptions& options = {});

struct OutputFile { std::string name, text; };
// <name>.h and <name>.cpp, with <name>_programs: what VectorUnit::add_natives takes. Of programs that are the same one stays. With `files` above 1 the functions go to <name>.0.cpp, <name>.1.cpp ..., so that compilers can
// work on them at the same time.
std::vector<OutputFile> output(const std::vector<Translation>& programs, const std::string& name, unsigned files = 1);
bool write_files(const std::string& folder, const std::vector<OutputFile>& files, std::string& error);

}  // namespace nue::legacy::ps2::vu_recomp
