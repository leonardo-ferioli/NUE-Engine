// What the machine knows before each instruction of a function, whichever path led there: the states of the blocks, joined where paths meet, until nothing changes.
#pragma once
#include "analyse/machine.hpp"

#include <functional>
#include <map>
#include <set>
#include <vector>

namespace nue::legacy::ppc::tool::analysis {

class Flow {
public:
    // The code of [start, end) that is marked kReached; the targets of its jumps are marked kBlock. `roots`: places in it that are entered from nobody knows where.
    Flow(const Unit& unit, const Code& code, const Machine& machine, const std::map<uint32_t, JumpTable>& tables, uint32_t start, uint32_t end)
        : unit_(unit), code_(code), machine_(machine), tables_(tables), start_(start), end_(end) {}

    // False: this takes too long, and nothing is known.
    bool run(const std::vector<uint32_t>& roots = {});
    // Afterwards: see(instruction, the state before it), once for every instruction that a path leads to.
    using See = std::function<void(const Insn&, const State&)>;
    void each(const See& see) const;

private:
    struct Node { State in; uint32_t visits = 0; };
    using Go = std::function<void(uint32_t, const State&)>;
    void walk(uint32_t from, State s, const See& see, const Go& go) const;
    void enter(uint32_t to, const State& s);
    bool inside(uint32_t address) const { return address - start_ < end_ - start_ && code_.is(address, kReached); }

    const Unit& unit_;
    const Code& code_;
    const Machine& machine_;
    const std::map<uint32_t, JumpTable>& tables_;
    uint32_t start_, end_;
    std::map<uint32_t, Node> nodes_;            // by the address of their first instruction
    std::set<uint32_t> waiting_;                // the lowest first: mostly the order in which the code runs
    mutable uint64_t steps_ = 0;
};

}  // namespace nue::legacy::ppc::tool::analysis
