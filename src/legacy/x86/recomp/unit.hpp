// One program on its way through the recompiler: what the loader said, what the configuration asks, what the analysis found. The parts of the tool meet here.
//
//   recomp/config.cpp      TOML -> Options                        analyse/            Program -> functions, jump tables, places to resume at
//   recomp/translate.cpp   a function -> C++, one instruction at a time, by the groups listed in emitter.hpp
//   recomp/output.cpp      files
#pragma once
#include "analyse/decode.hpp"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace nue::legacy::x86::tool {

struct JumpTable {
    uint32_t at = 0;                                    // the jmp
    std::vector<uint32_t> targets;                      // each one once, in the order of the table
    std::vector<std::pair<uint32_t, uint32_t>> bytes;   // [begin, end): what was read, the addresses and the bytes that choose among them. In a code section this is no code
    bool bounded = true;                                // false: nothing before the jump says how long the table is, and its end is a guess
};

// Who says that a function begins somewhere. The first three cut the functions that run into it (a jump there is a tail call). The others get a function for calls
// through pointers, and code that runs through them stays whole: a loop that is cut at one of its turns would call itself at each.
//   Called   a direct call; or a jump to what stands behind int3 as functions do      Tail     where a function whose size was given leaves to, and what `push; ret` names
//   Resume   exceptions.cpp                                                            Pointer  data, or an immediate
//   Seen     a run of the game went there and the table did not have it                Gap      code that nothing names, behind padding
enum class Start : uint8_t { Entry, Configured, Called, Resume, Seen, Tail, Pointer, Gap };
inline bool is_strong(Start s) { return s <= Start::Called; }
const char* start_name(Start s);                        // "called": in reports, and `found` of [[function]]
bool start_from(const std::string& name, Start& start);

struct Options {
    std::filesystem::path program, out;                 // folders
    uint32_t files = 1;                                 // the code goes into <name>.0.cpp ... <name>.<files - 1>.cpp, cut by address
    bool comments = false;                              // the guest's instruction above each line
    bool allow_unresolved = false;                      // problems are warnings, and the code stops at each when it gets there
    // memory
    uint32_t high = 0;                                  // X86_HIGH: from here on an address may be hardware. 0: the program touches none
    uint32_t alias = 0, alias_size = 0, alias_to = 0;   // a second view of memory: [alias, alias + size) is [alias_to, ...)
    std::vector<std::pair<uint32_t, uint32_t>> no_hardware;     // [begin, end): code whose accesses through registers never are hardware
    // what the analysis must take as given
    std::map<uint32_t, uint32_t> functions;             // address -> size, 0: as found. With a size the function is what it reaches of [address, address + size), and nothing cuts it
    std::map<uint32_t, Start> found;                    // of those: why a run found them, when a report is given back. Not here: Start::Configured
    std::map<uint32_t, JumpTable> jump_tables;
    std::vector<std::pair<uint32_t, uint32_t>> data;    // [begin, end) inside code sections
    std::set<uint32_t> host_functions;                  // replaced by the port: always called through the table, never translated
    std::set<uint32_t> no_return;
    std::set<uint32_t> resume, setjmp_functions;
    std::filesystem::path seen;                         // addresses that a run of the game called and the table did not have, one in each line
    bool pointers = true, gaps = true;                  // look for functions in data and between functions
    std::filesystem::path report;                       // what the analysis found, as TOML that can be given back
    // speed and exactness
    bool live_flags = true;                             // false: every flag, always
    bool registers_as_locals = false;
    std::map<uint32_t, std::pair<int, int>> x87_depth;  // functions that take or leave values on the x87 stack: address -> depth at entry, at exit
};
bool read_options(const std::filesystem::path& toml, Options& options, std::string* error);

struct Function {
    uint32_t entry = 0;
    Start start = Start::Called;
    std::string name;                                   // of the generated function: <program>_<address in hexadecimal>
    std::vector<uint32_t> code;                         // addresses of its instructions, ascending. Two functions may share some
    std::set<uint32_t> labels;                          // those that something jumps to
    std::set<uint32_t> resume;                          // places to resume at that belong to this one's activation (resume.hpp)
    bool funclet = false;                               // of its places, those of tables lie in the frame it was called with: a catch block with a try inside
    bool frame_pointer = false;                         // ebp is set once from esp: [ebp + n] is the stack
};

struct Unit {
    Program program;
    Options options;
    std::unique_ptr<Decoder> decoder;
    std::map<uint32_t, Function> functions;             // by entry
    std::map<uint32_t, JumpTable> jump_tables;          // by the address of the jmp
    std::map<uint32_t, uint32_t> resume;                // place to resume at -> function that owns it
    std::unordered_map<uint32_t, const ImportSlot*> imports;    // by the address of the slot
    std::set<uint32_t> no_return;                       // functions that do not come back: the configuration's, and those whose every path says so
    std::set<uint32_t> breakpoints;                     // int3 with more of the function behind it
    std::unordered_map<const Section*, std::vector<uint8_t>> cover;     // what each byte of a code section turned out to be: Discovery::Cover
    std::vector<std::string> problems;                  // what cannot be translated faithfully: the tool fails unless allow_unresolved

    void problem(std::string text) { problems.push_back(std::move(text)); }
    const Function* function_at(uint32_t address) const { const auto f = functions.find(address); return f == functions.end() ? nullptr : &f->second; }
    bool is_data(uint32_t address) const;               // in a code section: said so by the configuration, or read as a table
    // The instruction's flow with what the configuration and the analysis know: callees that do not return, int3 that do.
    Flow flow(const Insn& i) const;
};

bool open_program(Unit& unit, std::string* error);      // reads options.program and makes the decoder
void find_functions(Unit& unit);                        // analyse/functions.cpp: everything of Unit below `decoder`, from the program and the options
std::string summary(const Unit& unit);                  // one line: functions by the reason they were found, bytes of the code sections by what they are
bool write_files(Unit& unit, std::string* error);       // translates everything into options.out. Files that would not change are left alone

}  // namespace nue::legacy::x86::tool
