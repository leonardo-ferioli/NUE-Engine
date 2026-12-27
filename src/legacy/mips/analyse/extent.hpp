// One function, from its first instruction: which instructions belong to it, where control enters them, and what they call. The walk follows every path (branches, jumps, tables, the instruction after a
// call) and stops where the function does; what is never reached is not looked at, so data between two parts of a function does no harm.
#pragma once

#include "analyse/analysis.hpp"
#include "analyse/state.hpp"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace nue::legacy::mips::recomp::analyser {

// A jump table in memory. `entries` are the addresses that it leads to, one for each index.
struct Table {
    uint32_t section = 0, address = 0;                   // of its first entry
    bool bounded = false;                                // a comparison before the jump says how many there are
    std::vector<uint32_t> entries;
    uint32_t end() const { return address + uint32_t(entries.size()) * 4; }
};
using TableStarts = std::set<std::pair<uint32_t, uint32_t>>;       // section, address

// The table behind a jump to `to`, when the register was loaded from one. Every entry is the address of an instruction of the section `code`. Without a bound the table ends at the first word that is not
// an address in [begin, limit), or where another one of `known` begins. (tables.cpp)
bool find_table(const Image& image, const Code& code, const State& state, const Value& to, uint32_t begin, uint32_t limit, const TableStarts& known, Table* out);

enum Mark : uint8_t {
    kReached = 1,                                        // control comes here
    kSlot = 2,                                           // runs as the delay slot of the instruction before it
    kJoined = 4,                                         // something jumps here
    kAfterCall = 8,                                      // follows a call, a syscall or a break (and perhaps some nops)
};

struct Walk {
    uint32_t begin = 0, end = 0;                         // `end`: after the last instruction that is reached
    std::vector<uint8_t> marks;                          // Mark bits, one byte for each word from `begin`
    uint8_t mark(uint32_t address) const { const size_t n = (address - begin) >> 2; return address >= begin && n < marks.size() ? marks[n] : uint8_t(0); }

    std::set<uint32_t> labels, pointer_jumps, returns;   // as in GuestFunction
    std::vector<JumpTable> tables;
    std::vector<Table> read;                             // those of `tables` that were found in memory

    struct Transfer {
        uint32_t from = 0, target = 0;
        int section = -1;                                // of the target, when a relocation says it
        bool kept_ra = false;                            // the function had put its return address away before this call
    };
    std::vector<Transfer> calls;                         // jal, bal, and jalr to an address that is known
    std::vector<Transfer> leaves;                        // jumps and branches to other functions, and the address after the function when control goes on there
    std::set<uint32_t> formed;                           // addresses that the code makes in a register
    std::set<uint32_t> touched;                          // addresses that the code loads from or stores to
    std::vector<Problem> problems;
    unsigned odd_reads = 0;                              // uses of registers that a function does not get anything in
    bool comes_home = false;                             // returns somewhere
    bool goes_away = false;                              // jumps to another function or through a pointer
    bool stops = false;                                  // ends with a call that does not come back, or in a loop
    bool falls = false;                                  // goes on into what is at `limit`
    std::set<uint32_t> no_way_back;                      // places after calls from which it would return with its frame still there: what is there belongs to another function
    bool unbalanced = false;                             // returns or goes away with a stack pointer that is not the one it was entered with: it begins in the middle of a function
};

struct Extent {
    uint32_t begin = 0;
    uint32_t limit = 0;                                  // nothing from here on belongs to the function: the next function that is certain, or the end of the section
    bool sized = false;                                  // somebody said how long the function is, and `limit` is there
    std::set<uint32_t> landings;                         // places inside it, besides its beginning, that something has the address of
};
// `starts`: whether a function is known to begin at an address of this section.
using Starts = std::function<bool(uint32_t)>;

Walk walk(const Image& image, const Code& code, const Extent& extent, const Starts& starts);

}  // namespace nue::legacy::mips::recomp::analyser
