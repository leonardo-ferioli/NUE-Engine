// The functions of the output: which instructions each one has, and its text.
#pragma once

#include "emit/emit.hpp"

namespace nue::legacy::sm83::recomp {

// A run of instructions of one bank in one window, in the order of their addresses.
struct Run {
    std::string name;                              // with the prefix: sm83_b005_4A20, or sm83_w005_0150 for another bank than 0 seen at 0000
    std::vector<Location> code;                    // never empty
    unsigned end = 0;                              // the address after its last byte
    const Location& begin() const { return code.front(); }
};

// Where a run is cut: more than `gap` bytes that nobody found code in, or a function that would be slow to compile.
struct Limits { unsigned gap = 32, instructions = 1500; };

// `apart`: places where a function begins whatever is before them, and that are reached through the run loop also from inside of it: the ones that have a hook.
std::vector<Run> split(const Analysis& analysis, const std::string& prefix, const std::set<Location>& apart, const Limits& limits = {});

std::string emit_function(const Run& run, const Analysis& analysis, const std::set<Location>& apart);

}  // namespace nue::legacy::sm83::recomp
