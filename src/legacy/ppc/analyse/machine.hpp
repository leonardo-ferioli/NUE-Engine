// As much of the processor as it takes to see where a bctr goes and what a store is aimed at: numbers that two instructions make (lis, addi), numbers in memory
// that does not change, an index with its limits, the entry of a table. An instruction this machine does not know leaves an unknown number behind. The idea is
// that of decomp-toolkit's `vm.rs` (docs/THIRD_PARTY_PPC.md); what differs is that states meet where paths do (flow.hpp), so that a number is only taken for known
// when it is the same on every path, and that every unknown number has a name.
//
// The names say which registers hold the same number. After `cmplwi r3, 8; slwi r0, r3, 2; bgt default` the limit of r3 is one of r0, and the switch may look at
// r3, which still has the index, where the table was read with r0.
//
// Calls follow the calling convention: r1, r2, r13 and r14 to r31 come back as they were, except from the helpers that restore them.
#pragma once
#include "analyse/accesses.hpp"
#include "analyse/code.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <unordered_set>
#include <vector>

namespace nue::legacy::ppc::tool::analysis {

inline constexpr int32_t kLowest = std::numeric_limits<int32_t>::min(), kHighest = std::numeric_limits<int32_t>::max();

struct Value {
    enum Kind : uint8_t {
        None,
        Number,                 // `add`
        Index,                  // ((symbol + bias) << shift) + add, and (symbol + bias), as a signed number, lies in [low, high]
        Entry,                  // (entry << shift) + add, where entry are the `width` bytes at table + ((symbol + bias) << stride)
    };
    Kind kind = None;
    uint8_t shift = 0, stride = 0, width = 0;
    bool sign = false;          // of the entry
    bool checked = false;       // a comparison of the program gives `high`, and not only the size of what was loaded
    bool presumed = false;      // comes from memory that the program could change
    uint32_t add = 0, table = 0;
    int32_t bias = 0, low = kLowest, high = kHighest;
    uint64_t symbol = 0;
    bool named() const { return kind == Index || kind == Entry; }
};
Value number(uint32_t n);
bool same(const Value& a, const Value& b);                  // but for limits and doubts

struct Fact {                   // what a comparison left in a field of the condition register: symbol + bias against limit
    uint64_t symbol = 0;
    int32_t bias = 0, limit = 0;
    bool sign = false, known = false;
    bool operator==(const Fact&) const = default;
};
struct Slot {                   // a number that the function put into its frame, by its distance from r1 as the function was called
    int32_t offset = 0;
    uint32_t bytes = 0, number = 0;
    bool operator==(const Slot&) const = default;
};

inline constexpr uint32_t kCtr = 32, kLink = 33, kValues = 34;
struct State {
    std::array<Value, kValues> v;               // r0 to r31, CTR, LR
    std::array<Fact, 8> cr;
    std::vector<Slot> slots;
};

class Machine {
public:
    // `function`: where the function starts that the states are of. `restores`: labels of helpers that give r14 to r31 back to the caller's caller.
    Machine(const Unit& unit, uint32_t function, const std::unordered_set<uint32_t>& restores) : unit_(unit), function_(function), restores_(restores) {}

    State entry() const;                                    // r2 and r13 are what the program says, the rest is the caller's
    State anywhere(uint32_t address) const;                 // a place that is reached nobody knows how
    void step(State& s, const Insn& i) const;               // any instruction but a branch
    void call(State& s, const Insn& i) const;               // a branch with link, back from where it went
    void refine(State& s, const Insn& branch, bool taken) const;        // what a conditional branch says about the registers on each of its two ways
    // Two paths meet at `block`. Whether `into` knows less now. `widen`: this has gone on for a while, and limits that still move are given up.
    bool join(State& into, const State& from, uint32_t block, bool widen) const;

    bool has_frame(const State& s) const;                   // r1 is not what it was when the function was called
    Value address(const State& s, const Insn& i, const Access& a) const;       // the effective address; None: unknown

private:
    enum Origin : uint32_t { Defined, Old, Joined, Entered };
    static uint64_t name(uint32_t address, uint32_t reg, Origin o) { return uint64_t(address) << 8 | uint32_t(o) << 6 | reg; }
    static Value unknown(uint64_t symbol, int32_t low = kLowest, int32_t high = kHighest);
    static bool made_at(const Value& v, uint32_t address);
    bool linked(const Insn& i) const { return !unit_.linked.empty() && unit_.linked.contains(i.address); }

    void renew(State& s, uint32_t at) const;
    void define(State& s, const Insn& i, uint32_t reg, int32_t low = kLowest, int32_t high = kHighest) const;
    void rotate(State& s, const Insn& i, uint32_t shift, uint32_t first, uint32_t last) const;
    void move(State& s, const Insn& i, const Access& a) const;
    bool load(const State& s, const Insn& i, const Access& a, const Value& from, Value& v) const;
    void store(State& s, const Insn& i, const Access& a, const Value& to) const;
    void compare(State& s, const Insn& i) const;
    void other(State& s, const Insn& i) const;
    bool of_stack(const Value& v, int32_t& offset) const;

    const Unit& unit_;
    uint32_t function_;
    const std::unordered_set<uint32_t>& restores_;
};

}  // namespace nue::legacy::ppc::tool::analysis
