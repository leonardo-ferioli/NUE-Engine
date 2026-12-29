// What one statement does with the registers: which names of the text become locals, and what the words of the closed list let others see.
#pragma once
#include "tool/locals/locals.hpp"

namespace nue::legacy::arm::tool::locals {

struct Edit { uint32_t from, to; uint32_t reg; std::string text; };     // of the text, if `reg` is kept

// An access that may go to a device: the tokens of its arguments, the first of which is the address.
struct Access {
    Word::Memory kind = Word::None;
    std::vector<std::pair<uint32_t, uint32_t>> arguments;               // from the first token to before the last
    std::string_view base;                                              // the address is this name and a number; empty: something else
    uint32_t offset = 0;
};

struct Facts {
    Set reads, writes;
    Set defines;                                        // written at the start of the statement: what was in it before does not matter
    Set sees, changes;
    bool leaves = false, rare = false, poll = false;
    bool rounds = false;                                // it calculates in the mode that the guest has set
    std::vector<std::pair<uint32_t, uint32_t>> arguments;               // of the word that polls
    std::vector<Access> accesses;
    std::vector<Edit> edits;
};

bool scan(const Machine& machine, const Text& text, const Node& node, Facts& facts, std::string* why);

}  // namespace nue::legacy::arm::tool::locals
