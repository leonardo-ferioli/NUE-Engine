// Which words of a program are instructions. Only following the code tells: nothing in the local store separates it from tables, strings and numbers, and most words are the code of
// some instruction.
//
// What is certain is followed wherever it leads: the entry, what the configuration and the symbols name, the targets of branches and calls, and the instruction behind a call of a
// function that comes back. What is only likely is tried first: behind a stop, behind a call that seems not to come back, a word that looks like the address of a function. A trial that
// meets a word that is no instruction, or leaves the program, was no code, and nothing of it is kept.
#pragma once
#include "analyse/flow.hpp"

namespace nue::legacy::cell_spu::tool {

class Explorer {
public:
    explicit Explorer(Unit& unit) : u_(unit) {}

    void follow(uint32_t from, bool sure);          // everything that `from` leads to. sure: what cannot be translated there is a problem
    bool attempt(uint32_t from);                    // follows it when all of it is code. True: `from` is code, now or before
    bool settle();                                  // calls that come back, and then what is only likely, until nothing is added. True: something was

    void function(uint32_t start) { starts_.insert(start); }
    const std::set<uint32_t>& starts() const { return starts_; }                    // where functions begin: what was called, and what function() said
    void place(uint32_t at) { places_.insert(at); }
    const std::set<uint32_t>& places() const { return places_; }                    // code that something leads to, though nobody can say what: a function only when no other has it

    // A branch whose register holds one number, as far as the code is known. More of it may turn up and lead there with another one, so it is looked at again each time.
    bool lone(uint32_t branch) const { return lone_.contains(branch); }
    void now_lone(uint32_t branch) { lone_.insert(branch); }
    void no_longer_lone(uint32_t branch) { lone_.erase(branch); }
    void leads_on(uint32_t branch) { leads_on_.insert(branch); }                    // it goes elsewhere as well, and nobody can say where: it may be a return

private:
    void step(uint32_t address, const isa::Insn& n, bool sure, std::vector<uint32_t>& open, bool& on);
    void called(uint32_t target, bool sure, std::vector<uint32_t>& open);
    bool known(uint32_t call, const isa::Insn& n) const { return !leads_away(u_, n, call) && u_.program.holds(isa::target(n, call)); }     // what a call leads to is here
    void work_out_returns();
    bool begins_well(uint32_t from) const;          // up to the first branch
    bool does_something(uint32_t from) const;
    bool behind(uint32_t call);                     // the code behind a call that comes back

    Unit& u_;
    std::set<uint32_t> starts_, places_, lone_, leads_on_;
    std::vector<uint32_t> doubtful_;                // targets of calls in code that is not certain
    Words returns_;                                 // from here the program may get to a branch to a register that is no table: a return, as far as anybody can tell
    Words refused_;                                 // trials that failed
};

}  // namespace nue::legacy::cell_spu::tool
