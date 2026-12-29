// Where an instruction of a function leads, as its C++ does it. The work on registers and the translation agree on it here.
#pragma once
#include "analyse/flow.hpp"

namespace nue::legacy::cell_spu::tool {

struct Way {
    enum Kind : uint8_t {
        Here,               // a label of the same function
        Other,              // a place in another function, which is called in its last act
        Out,                // no code of this program: run() has to find out
    };
    Kind kind = Out;
    uint32_t to = 0;
    bool looks = false;     // Here: the program looks up first, whether it has to stop, or an interrupt waits. The registers go back to the context when it does
    bool leaves() const { return kind != Here || looks; }
};
// To the next instruction. No branch, so nothing is looked at.
Way way_on(const Unit& unit, const Function& function, uint32_t from);
// By a branch at `from`. `enables`: it allows interrupts.
Way way_to(const Unit& unit, const Function& function, uint32_t from, uint32_t to, bool enables = false);

}  // namespace nue::legacy::cell_spu::tool
