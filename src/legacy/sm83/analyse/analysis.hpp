// What the analysis finds in a ROM before any code is written: which bytes are instructions, seen in which window with which bank, and how that is known. A wrong guess costs some bytes of code and nothing
// else: the translation of the bytes at an address is right whatever they were meant to be, and it runs only if pc gets there with that bank shown.
#pragma once

#include "config/config.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::sm83::recomp {

// How an instruction was found: the first way that reached it.
enum class Found : uint8_t { entry, configured, symbol, trace, jump, call, far_call, table, inline_arguments, pointer, count };

struct Site { isa::Instruction instruction; Found found = Found::entry; };

// plain: addresses of 16 bits one behind the other, low byte first, as [[jump_table]] describes them. target_bank: of the ones at 4000, or -1 when it is the table's own.
struct TableFound { Location where; unsigned entries = 0; bool plain = true; int target_bank = -1; };
struct Unresolved { Location where; std::string why; };            // a JP HL or a call into a bank that is not known: normal, listed in the report

struct Analysis {
    std::map<Location, Site> code;                                 // instructions may overlap: a jump into the operand of another one is legal
    std::set<Location> entries;                                    // where control arrives from somewhere else than the instruction before
    std::vector<TableFound> tables;
    std::vector<Unresolved> unresolved;
    std::map<Location, std::string> names;
};

// Problems: an entry, table or block of the configuration that does not decode or lies outside of the ROM; fewer than 16 instructions found from 0100.
Analysis analyse(const Config& config, Problems& problems);

// `analysis` of the configuration: the result as TOML, in the form that the configuration takes.
bool write_analysis(const std::string& path, const Analysis& analysis);

}  // namespace nue::legacy::sm83::recomp
