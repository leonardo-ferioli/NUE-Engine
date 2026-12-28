// The text of a translated program (include/nue_legacy/ps2/vu_recomp/code.hpp says what it is made of).
#pragma once

#include "analyse/graph.hpp"

#include <cstdarg>
#include <string>

namespace nue::legacy::ps2::vu_recomp {

struct Text {
    std::string text;
    [[gnu::format(printf, 2, 3)]] void add(const char* format, ...);
    [[gnu::format(printf, 2, 3)]] void line(const char* format, ...);                 // inside a pair: eight spaces before it, and an end
};

// What the halves of a pair are told besides the instruction
struct Pair {
    const Instruction& i;
    const Node& node;
    uint32_t at = 0, on = 0;                                     // its place, and the one that a link names: behind the slot
    uint32_t mask = 0;                                           // of addresses in the code memory
    unsigned unit = 1;
    unsigned elapsed = 0;                                        // Flight::t has the cycles until the block began; this pair begins so many later
};

// emit/upper.cpp. Before the lower half: flags that the lower half reads have been put aside by `lower_reads`
void emit_upper(Text& out, const Pair& p);
// emit/lower.cpp
void emit_lower_reads(Text& out, const Pair& p);
void emit_lower(Text& out, const Pair& p);
void emit_arrivals(Text& out, const Arrivals& arrivals, const char* before);
// Makes room for a new version of a list, for the old ones that somebody still reads
void emit_push(Text& out, const char* name, unsigned versions, unsigned live_after);

// emit/function.cpp: the whole function
std::string emit_function(const std::string& name, const std::string& file, const Code& code, const Places& places, const Graph& graph, uint32_t start, unsigned* blocks);

}  // namespace nue::legacy::ps2::vu_recomp
