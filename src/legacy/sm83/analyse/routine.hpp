// What a routine does with what it is given: run once with unknowns in the registers, and applied at every place that calls it or jumps to it. One mechanism finds the bank that a routine selects, the calls into other
// banks that go through a routine of bank 0 (bank and address in registers, behind the CALL, or in a table that the routine reads), arguments behind a CALL and how many bytes they are, jumps through a table after
// an RST, and routines that never come back.
//
// The idea and the first four of these are ported from gbkit's recomp/farcalls.py (vs-sr-dev/gbkit 1bdfdc9360686213c518d33cb2e21ee1269875e3, MIT, Copyright (c) 2026 Samuele Voltan; text in licenses/), from
// straight lines to both ways of a condition, calls on the way, loops, and addresses with an index in them.
#pragma once

#include "analyse/constants.hpp"
#include "analyse/graph.hpp"

#include <map>
#include <set>
#include <vector>

namespace nue::legacy::sm83::recomp {

// Control goes to an address that is made of what the routine was given, or into the bank that is shown.
struct Transfer {
    Location at;                                   // the JP HL, RET, JP or CALL
    Value high, low;
    State state;                                   // then
    std::vector<Location> through;                 // the calls and jumps on the way there, and `at`: when a caller settles it, nobody has to ask at these places
};

struct Summary {
    std::vector<Transfer> transfers;
    std::set<Origin> exits;                        // the RET and JP HL that go back to the caller, each with the calls and jumps on the way there
    bool known = true;                             // every way through it was followed to its end
    bool returns = false;                          // control comes back behind the CALL
    int arguments = 0;                             // bytes there that belong to it; -1: as many as nobody knows ...
    int terminator = -1;                           // ... but they end with this one
    State after;                                   // when it comes back
};

struct RoutineLimits { unsigned steps = 600, calls = 4, transfers = 8, ways = 32; };       // steps: instructions, over all ways through one routine

class Routines {
public:
    Routines(const Config& config, const RomView& rom, const RoutineLimits& limits = {}) : config_(config), rom_(rom), limits_(limits) {}
    const Summary& of(const Location& entry);
private:
    const Config& config_;
    const RomView& rom_;
    RoutineLimits limits_;
    std::map<Location, Summary> known_;
};

// A place where a routine is entered: what the routine says, in the words of that place.
class Caller {
public:
    // `behind`: the address behind the CALL, or -1 when it is a jump.
    Caller(const Sight& sight, const State& state, const Location& site, int behind) : sight_(sight), state_(state), site_(site), behind_(behind) {}
    // `keep_index`: an index that came in a register stays one, although its value is known here: that is the table with all its entries.
    Value value(const Value& v, bool keep_index = false) const;
    // Everything that is known when the routine is at `s`: registers, memory, banks. The stack is the one before the CALL. `back`: it has come back. A bank that comes out of memory then is the one from before, put back:
    // programs keep the number of the present bank there.
    State outcome(const State& s, bool back) const;
private:
    Expression expression(const Expression& e, bool keep_index) const;
    const Sight& sight_;
    const State& state_;
    Location site_;
    int behind_;
};

}  // namespace nue::legacy::sm83::recomp
