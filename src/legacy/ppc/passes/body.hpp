// The text of a function as a graph: runs of lines that are left at their end only, and between them, each on its own, the lines where somebody else sees or
// changes the registers.
#pragma once
#include "passes/line.hpp"

#include <map>
#include <unordered_map>
#include <vector>

namespace nue::legacy::ppc::tool::passes {

struct Node {
    uint32_t first = 0, last = 0;       // lines [first, last)
    Does does = Does::Nothing;
    bool next = true;                   // the node after it can be reached from here
    int32_t callee = -1;                // Call, Tail: index of the body
    std::vector<uint32_t> to;           // other nodes that can be reached
    Regs use, def, kill;                // read before the node writes it; written; written as a whole
    Regs home;                          // arguments that go to the frame and are read by nothing else here
    Regs needs, gives;                  // Does::Helper
    // what flow.cpp finds
    Regs hard_after, soft_after;        // read later: by an instruction; by somebody who may read it, as the calling convention says
    Regs dirty;                         // before the node a local may be newer than the context
};

struct Body {
    const Function* function = nullptr;
    const std::string* text = nullptr;
    std::vector<uint32_t> lines;        // where each begins, and where the last one ends
    std::vector<Node> nodes;
    bool in_context = false;            // every register stays in the context, and `why`
    std::string why;
    bool unknown = false;               // calls something without a name, or the system
    bool changes_mode = false;          // it, or a function it calls, changes the rounding mode
    std::vector<int32_t> callees;
    Regs named, def;                    // by its own lines
    Regs kept;                          // it gives them back as they were, whatever it does with them (kept.hpp)
    Regs saved;                         // of those, the ones whose saves and restores were left out of the text
    // what flow.cpp finds
    std::vector<int32_t> callers;
    bool taken = false;                 // its address is somewhere in the program: a pointer may lead here
    Regs clobbers;                      // after a call the register may be another
    Regs hard_in, soft_in;              // read before it writes them: as hard_after and soft_after
    Regs results;                       // read by a caller afterwards

    std::string_view line(uint32_t n) const { return std::string_view(*text).substr(lines[n], lines[n + 1] - lines[n]); }      // with its end of line
};
using Names = std::unordered_map<std::string_view, int32_t>;            // of functions -> index of the body

void read_body(const Reader& reader, const Names& names, Body& body);

}  // namespace nue::legacy::ppc::tool::passes
