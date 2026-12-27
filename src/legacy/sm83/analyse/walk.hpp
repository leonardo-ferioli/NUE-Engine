// Follows the program: from the places that are known, both ways at a condition, past calls, with what registers and memory hold and which bank is at 4000.
//
// The unit is a line: instructions one behind the other, from a place where control arrives to one where it leaves or where others arrive too. For every such place (a head) there is one state, what all the ways there
// have in common; a line is followed again when that becomes less. And since what two ways do not have in common is often what matters (a bank, an address), every way is also looked at by itself, as far as its line goes.
#pragma once

#include "analyse/constants.hpp"
#include "analyse/graph.hpp"
#include "analyse/pointers.hpp"
#include "analyse/routine.hpp"
#include "analyse/tables.hpp"

#include <deque>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::sm83::recomp {

struct WalkLimits {
    unsigned states = 32;                          // ways to one place that are looked at each by itself
    unsigned push_distance = 12;                   // instructions between the PUSH of an address and the jump whose target returns there
    unsigned constant_distance = 8;                // and between LD HL,n16 and a JP HL whose routine in between nobody understands
    unsigned text = 1024;                          // bytes behind a CALL that end with a certain one
};

class Walk {
public:
    Walk(const Config& config, const RomView& rom, Graph& graph, const WalkLimits& limits = {});
    Graph& graph() { return graph_; }
    Tables& tables() { return tables_; }
    Pointers& pointers() { return pointers_; }

    void begin(const Location& where, Found how, Level level, const State& x);
    // Until there is nothing left to follow.
    void drain();
    // After Graph::sweep.
    void swept();

    State nothing_known(const Location& where) const;

    // An edge, and the state that goes along it; without `send` the state only counts when nobody has been there yet. False when nothing goes there: a guess that does not look like code, or something that turned out
    // not to be code before. `from` may be gone afterwards (Graph::reject).
    bool go(const Location& from, const Location& to, Found how, Strength strength, const State& x, bool send, bool next = false);
    // Whether a guess may go there: instructions that exist, up to one that leaves or calls; no filling, no bytes that are known for something else.
    bool plausible(const Location& where) const;

    // What is known about where a jump goes, when that is not in the instruction. One success is enough.
    void note(const Origin& origin, bool good, const std::string& why = {});
    void open(const Origin& origin, const std::string& why) { notes_[{origin.jump, origin.site}] = {false, why}; }
    std::vector<Unresolved> unresolved() const;

private:
    struct Head { State state; std::vector<uint64_t> seen; bool open = false; };
    struct Probe { Location at; State state; };
    struct Note { bool good = false; std::string why; };
    struct Line {                                  // what only counts as long as control goes on in the line
        bool compared = false;                     // the zero flag says whether `with` was `number`
        Value with;
        uint8_t number = 0;
        unsigned since_push = 1000, since_constant = 1000;
        uint16_t constant = 0;                     // of the last LD HL,n16
        int shown = -1;                            // the bank in the window of the line, before the instruction
    };
    struct Outcome { bool returns = true; unsigned arguments = 0; };

    // walk.cpp
    void arrive(const Location& at, State x);
    void again(const Location& at);
    void refuse(const Location& at);
    void forget();
    void run(const Location start, State x, bool send);
    bool decode(const Location& at, const Location& start, const State& x);
    bool next(Location& at, uint16_t address, State& x, const Line& line, Strength strength, bool send);
    Sight sight(const Location& at, const State& x) const;

    // walk_control.cpp: each returns whether the line goes on, and then `at` is where
    bool plain(Location& at, const isa::Instruction& i, State& x, Line& line, bool send);
    bool jump(Location& at, const isa::Instruction& i, State& x, const Line& line, bool send);
    bool call(Location& at, const isa::Instruction& i, State& x, const Line& line, bool send);
    bool come_back(Location& at, const isa::Instruction& i, State& x, const Line& line, bool send);
    void written(const Location& at, const Write& w, State& x);
    void stored(const Location& at, uint16_t address, const State& x);
    std::vector<Location> to(const Origin& origin, uint16_t address, const State& x, Found how, Strength least, bool send);
    bool indirect(const Origin& origin, const Value& high, const Value& low, const State& x, Found how, bool send, const Line* line);
    void pushed_return(const Location& at, const State& x, const Line& line, bool send);
    Outcome through(const Location& at, const Location& routine, State& x, bool called, bool send);
    void transfer(const Location& at, const Transfer& t, const Caller& caller, bool called, bool send);

    const Config& config_;
    const RomView& rom_;
    Graph& graph_;
    const WalkLimits limits_;
    Routines routines_;
    Tables tables_;
    Pointers pointers_;
    std::map<Location, Head> heads_;
    std::deque<Location> queue_;
    std::vector<Probe> probes_;
    std::map<std::pair<Location, Location>, Note> notes_;          // (jump, site)
    std::set<std::pair<Location, Location>> settled_;              // the same: somebody who calls the routine around the site knew the answer
};

// "01:4A20"
std::string name(const Location& where);
std::string hex(unsigned value, unsigned digits);

}  // namespace nue::legacy::sm83::recomp
