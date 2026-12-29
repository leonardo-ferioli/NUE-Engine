// One SPU program on its way through the recompiler: the bytes, what the configuration asks, what the analysis found. The parts of the tool meet here:
//
//   config.cpp      TOML -> Options
//   open.cpp        a program file or a raw image -> Program, and symbols.cpp
//   ../analyse/     Program -> code, tables, functions
//   registers.cpp   which registers a function has to load and to give back, and where; ways.cpp: where each instruction leads
//   translate.cpp   a function -> C++, one instruction at a time: compute.cpp, control.cpp
//   output.cpp      files
#pragma once
#include "decode/spu_isa.hpp"
#include "nue_legacy/cell_spu/context.h"

#include <bitset>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::cell_spu::tool {

inline constexpr uint32_t kWords = kLocalStore / 4;
using Words = std::bitset<kWords>;                  // a mark for each word of the local store

// What the configuration says about a branch to a register: README.md, [[table]].
struct TableOption {
    std::vector<uint32_t> labels;                   // the places it can go to, or:
    uint32_t address = 0, count = 0, base = 0;      // `count` words from `address` on, each a place when `base` is added
};

struct Options {
    std::filesystem::path file, out;
    std::string name;                               // of the image and of the files, and the beginning of every function's name. Empty: made from the file's
    std::optional<uint32_t> address;                // where a raw image lies. Program files say it themselves
    std::optional<uint32_t> entry;                  // where it begins; else the program file's, or the first byte
    std::optional<uint32_t> end;                    // no code from here on
    bool relocatable = false;                       // finds out itself where it lies: one translation for every address
    uint32_t files = 1;                             // the code goes into <name>.0.cpp ... <name>.<files - 1>.cpp, cut by address
    std::set<uint32_t> segments;                    // which of the program file's, from 0; empty: all. For overlays, which share their addresses
    std::set<uint32_t> functions, entries;          // places where a function begins; places that something leads to, inside of functions or not
    std::set<uint32_t> outside;                     // code that something else puts into the local store: branches there are no mistakes
    std::map<uint32_t, TableOption> tables;         // by the address of the branch
    bool comments = false;                          // the guest's instruction above each line
    bool allow_unresolved = false;                  // problems are warnings, and the code tells the host when it gets there
    bool bytes = true;                              // the image carries the code it was made from. Without, only its hash is compared at run time
    bool loop_checks = true;                        // every loop notices that the thread ends, that an interrupt waits, that somebody wrote to the local store
    bool exact_float = false;                       // single precision by integers: no state of the host needed
    std::optional<bool> float_flags;                // the flags of single precision in FPSCR; else when the program has an fscrrd
};
bool read_options(const std::filesystem::path& toml, Options& options, std::string* error);

struct Symbol { std::string name; uint32_t address = 0; bool function = false; };       // function: the file says that it is one

struct Program {
    std::string name;
    std::vector<uint8_t> memory;                    // the local store after the program was loaded
    Words there;                                    // what of it the file holds, and may be code
    uint32_t entry = 0;
    std::vector<Symbol> symbols;

    bool holds(uint32_t address) const { return address < kLocalStore && address % 4 == 0 && there[address / 4]; }
    uint32_t word(uint32_t address) const;          // address < kLocalStore, a multiple of 4
};

// A piece of C++ for one call target, or for a place that nobody calls and something leads to.
struct Function {
    uint32_t start = 0;
    std::string name;                               // <program>_<address in hexadecimal>
    std::vector<uint32_t> code;                     // the addresses of its instructions, in order. Every instruction belongs to one function
    std::set<uint32_t> entries;                     // the places besides `start` where it can be entered
    uint32_t circle = 0;                            // functions with the same number call or go to one another
};

struct Unit {
    Options options;
    Program program;

    // ---- what the analysis found
    Words code;                                     // instructions
    Words sure;                                     // ... that something certain leads to. In the others, what cannot be translated is no problem: it may be data
    Words tables;                                   // words that say where a branch goes, and are no instructions whatever they look like
    Words goes_on;                                  // calls and stops after which the next instruction is code
    std::map<uint32_t, std::vector<uint32_t>> targets;          // branches to a register -> the places they are known to go to. They may go elsewhere as well
    std::map<uint32_t, Function> functions;         // by their start
    std::vector<uint32_t> owner;                    // for each word: the start of the function it belongs to, or kNobody
    uint32_t begin = 0, end = 0;                    // of the image: from the first instruction to behind the last one
    bool float_flags = false;

    std::vector<std::string> problems;              // what cannot be translated: the tool fails, unless allow_unresolved
    std::vector<std::string> notes;                 // what whoever runs the tool may want to know

    static constexpr uint32_t kNobody = ~0u;
    isa::Insn insn(uint32_t address) const { return isa::decode(program.word(address)); }
    const Function* function_at(uint32_t address) const { const auto f = functions.find(address); return f == functions.end() ? nullptr : &f->second; }
    const Function* function_of(uint32_t address) const { return address < kLocalStore && owner[address / 4] != kNobody ? function_at(owner[address / 4]) : nullptr; }
    uint32_t offset(uint32_t address) const { return options.relocatable ? (address - begin) & kAddressMask : address; }        // as the image's table has it
    // An address of this program as the generated code writes it: a number, or `base + 0x10u` in a relocatable one.
    std::string place(uint32_t address) const;
};

bool take_program(Unit& unit, std::span<const uint8_t> file, std::string* error);       // the bytes of options.file: a program file, or a raw image
bool open_program(Unit& unit, std::string* error);                                      // the same with the file itself
void read_symbols(std::span<const uint8_t> elf, std::vector<Symbol>& symbols);          // nothing when the file has no table of them
void find_functions(Unit& unit);                                                        // analyse/: everything from `code` on
std::string translate(const Unit& unit, const Function& function);
bool write_files(Unit& unit, std::string* error);                                       // into options.out. Files that would not change are left alone

inline uint32_t next(uint32_t address) { return (address + 4) & kCodeMask; }            // round the end of the local store

}  // namespace nue::legacy::cell_spu::tool
