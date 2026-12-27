// Addresses that a program keeps in memory: one place stores the address of what comes next, another loads and jumps to it. The two are found in any order, so both are remembered by the cell, and what fits together is
// followed. Constants in cells that nobody jumps through are data.
//
// The method is retrorecomp's (Xalcker/retrorecomp 83259f0, gb/src/gbrecomp/gbrecomp.c, ram_ptr_*, MIT, Copyright (c) 2026 Xalcker; text in licenses/).
#pragma once

#include "analyse/graph.hpp"

#include <map>
#include <vector>

namespace nue::legacy::sm83::recomp {

class Walk;

class Pointers {
public:
    // The word at `cell` was given the address `target`. `bank`: what an address at 4000 means there, or -1.
    void stored(uint16_t cell, uint16_t target, int bank, const Location& by);
    // Control goes to what is in `cell`. `banks`: the ones that can be at 4000 then.
    void used(uint16_t cell, const Origin& origin, const std::vector<uint16_t>& banks);
    // Follows what fits together. False when nothing is new since the last call.
    bool explore(Walk& walk);

private:
    struct Stored { uint16_t target; int bank; Location by; friend bool operator==(const Stored&, const Stored&) = default; };
    struct Used { Origin origin; std::vector<uint16_t> banks; friend bool operator==(const Used&, const Used&) = default; };
    struct Pair { std::vector<Stored> stored; std::vector<Used> used; };
    std::map<uint16_t, Pair> cells_;
    bool new_ = false;
};

}  // namespace nue::legacy::sm83::recomp
