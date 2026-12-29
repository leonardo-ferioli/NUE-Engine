// What nue_arm_recomp is told: one TOML file per program. README.md of src/legacy/arm lists the keys; an unknown one is an error, because a misspelt option that does
// nothing costs an afternoon.
#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace nue::legacy::arm::tool {

enum class Landings { None, Auto, All };        // places in the middle of a function where the guest can come back to
enum class SafePoints { None, Loops, Blocks };  // where generated 32-bit code lets time pass: nowhere, at backward branches, at the end of every block with its cycles

// Guest registers in local variables, as the options file says it: README.md, "Speed". At most so many of each kind in a function; the flags come with the general ones.
struct Locals {
    static constexpr uint32_t kUsual = 0xFFFFFFFF;      // `true`: as many as are known to be good (tool/keep.cpp)
    uint32_t general = 0, vectors = 0;
    bool convention = false;                    // calls_change = "convention": a call keeps the registers that the calling convention says it keeps
};

struct Options {
    std::filesystem::path program, out;         // the folder that arm::save() wrote; the folder for the code. Relative to the file
    uint32_t files = 1;                         // the code is cut into this many files by address. 0: a file for every `functions_per_file` functions
    uint32_t functions_per_file = 3000;
    bool comments = true;                       // the instruction before the code that it became
    bool allow_problems = false;                // what could not be translated stops at run time instead of failing the tool

    // ---- help for the analysis. 32-bit code addresses carry the state in bit 0
    std::set<uint64_t> entries;                 // functions that nothing in the program points to
    std::filesystem::path entries_file;         // the same, one hexadecimal number per line: what a run of the game missed
    std::map<uint64_t, uint64_t> functions;     // address and size, when the analysis finds another size
    std::map<uint64_t, std::vector<uint64_t>> switches;     // address of the jump, its targets
    std::set<uint64_t> no_return;               // functions that never come back
    std::set<uint64_t> long_branches;           // 32-bit code: a Thumb bl that is a far branch, where the analysis took it for a call
    std::set<uint64_t> landing_points;          // return addresses that something jumps back to, beside those the analysis finds
    std::map<uint64_t, uint64_t> data;          // address and size of data between code

    // ---- 32-bit code
    Landings landings = Landings::Auto;
    SafePoints safe_points = SafePoints::Loops;
    bool flat_memory = false;                   // else pages. By default flat for v6k and v8a32
    bool extents = false;                       // the A32Extent of every function: code that others replace in memory
    std::map<std::string, uint32_t> cycles;     // for SafePoints::Blocks: costs by name, given by the console (README.md, "Time")
    // ---- 64-bit code
    bool check_returns = false;                 // A64_CHECK_RETURNS
    // ---- speed
    Locals locals;                              // the tool does it when all functions are written
    bool registers_as_locals = false, vectors_as_locals = false;        // the same with the usual numbers, done by the emitters: for who calls them without the tool

    std::map<std::string, uint32_t> given;      // the keys of the file, each with its line: for messages about what does not fit the program
};

// False, with the file and the line in `error`, for a key that nothing has, a value of the wrong kind or size, or a file that cannot be read.
bool read_options(const std::filesystem::path& file, Options& options, std::string* error);

}  // namespace nue::legacy::arm::tool
