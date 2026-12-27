// Where a bctr goes, from what is known of CTR when the code gets to it. Every compiler's switch comes to one of these:
//
//   absolute     lis/addi table; slwi; lwzx; mtctr; bctr            the table lies in data: CodeWarrior, Green Hills, SN Systems
//   relative     lwz table, x(r2); slwi; lwzx; add; mtctr; bctr     its entries count from the table, which follows the bctr: GCC for PlayStation 3
//   a place      lis/addi; slwi; add; mtctr; bctr                   into a row of `b`, or of bodies of one size: Green Hills, and hand-written code
//
// with entries of one, two or four bytes, the table's address made by two instructions, read from the TOC or a constant, or kept in a register or in the frame. A table of
// distances behind its bctr is known by its own numbers when its address is not.
// Every label has to be an instruction, of this function or the first of another. A table that does not hold is refused as a whole.
#pragma once
#include "analyse/machine.hpp"

#include <vector>

namespace nue::legacy::ppc::tool::analysis {

struct Jump {
    enum What : uint8_t {
        Unknown,                        // somewhere inside, and nobody can say where
        Switch,                         // to the labels of `table`
        Leaves,                         // a call at the end of the function, through a pointer
    };
    What what = Unknown;
    JumpTable table;
    std::vector<uint32_t> functions;    // of Leaves: functions it is known to go to
    uint32_t place = 0, bytes = 0;      // the table in memory, when there is one
};
bool same(const Jump& a, const Jump& b);

struct JumpAt {                         // a bctr in the function that begins at `start`, whose code ends at `end` at the latest
    const Unit& unit;
    const Code& code;
    const Machine& machine;
    uint32_t at, start, end;
};
Jump read_jump(const JumpAt& where, const State& s);

}  // namespace nue::legacy::ppc::tool::analysis
