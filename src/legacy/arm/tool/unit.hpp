// One run of the tool: a program, its options, what went wrong, and the pieces of code that become files. The two front ends (a32/, a64/) fill `code`; output.cpp
// writes it.
#pragma once
#include "nue_legacy/arm/program.hpp"
#include "tool/options.hpp"

#include <fmt/format.h>

#include <map>
#include <string>
#include <vector>

namespace nue::legacy::arm::tool {

struct Entry { uint64_t key = 0; std::string function; };                          // a row of the module's table of functions
struct Extent { uint64_t address = 0, size = 0; uint32_t crc = 0; };
struct Resume { uint64_t offset = 0, function = 0; };
struct Kept { uint32_t registers = 0, loads = 0, stores = 0; std::string refused; };      // what the pass for registers in local variables did to a function

struct Unit {
    Options options;
    Program program;
    std::vector<std::string> problems;                  // each makes the tool fail unless allow_problems is on
    std::vector<std::string> notes;                     // guesses that were dropped, sizes that were corrected

    // ---- from the front end
    std::map<uint64_t, std::string> code;               // by the function's key: its whole text
    std::map<uint64_t, std::string> names;              // by the function's key: what it is called
    std::vector<Entry> entries;                         // keys that the console may go to: the functions, and the landings inside them
    std::vector<Extent> extents;                        // one for each entry when options.extents
    std::vector<Resume> resumes;                        // A64

    // ---- from the tool itself
    std::map<uint64_t, uint32_t> instructions;          // by the function's key: how many it has. Only when somebody asked for statistics
    std::map<uint64_t, Kept> kept;                      // by the function's key, with options.locals

    template <class... A> void problem(fmt::format_string<A...> text, A&&... a) { problems.push_back(fmt::format(text, std::forward<A>(a)...)); }
    template <class... A> void note(fmt::format_string<A...> text, A&&... a) { notes.push_back(fmt::format(text, std::forward<A>(a)...)); }
};

namespace a32 { void translate(Unit& unit); }           // a32/translate.cpp
namespace a64 { void translate(Unit& unit); }           // a64/translate.cpp

// options.locals: guest registers in local variables, in the finished text of every function. A function that the pass does not understand stays as it is, with a note.
// keep.cpp
void keep_registers(Unit& unit);

// <name>_config.h, <name>.h (declarations), <name>.<n>.cpp (code, cut by address so that a change rebuilds one file), <name>.module.cpp (the A32Module or A64Module).
// A file whose text did not change is left alone, and code files of an earlier run that this one has no use for are removed.
bool write_files(const Unit& unit, std::string* error);
size_t code_files(const Unit& unit);                    // how many <name>.<n>.cpp that makes

uint32_t crc32(const uint8_t* bytes, size_t count);

}  // namespace nue::legacy::arm::tool
