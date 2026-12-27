// What the registers hold at one point of a function, as far as the instructions before it tell: constants, scaled indices, addresses made of both, words loaded from a table. The walk through a function
// (extent.cpp) carries a State along each path; a `jr` then only has to look at what its register holds.
//
// The idea of following each register from lui to jr is N64Recomp's (src/analysis.cpp, https://github.com/N64Recomp/N64Recomp 598ce2080004a5672d604dceadbda436045307b7, MIT, Copyright (c) 2024 Wiseguy;
// licenses/N64Recomp__N64Recomp.txt), which does it in one pass over the function in the order of the addresses. Here it goes along the paths that control takes, and remembers which unknown number an index
// is, so that the comparison that guards a table can be found again.
#pragma once

#include "analyse/image.hpp"

#include <map>
#include <tuple>
#include <utility>
#include <vector>

namespace nue::legacy::mips::recomp::analyser {

struct Value {
    enum Kind : uint8_t {
        unknown,       // root + add. `root` stands for a number that nobody knows here: 1 to 31, what that register held when the function was entered; from 32 on, the results of instructions
        constant,      // add
        scaled,        // (root + index) * 4
        indexed,       // add + (root + index) * 4
        loaded,        // add + the word at table + (root + index) * 4
        below,         // 1 when root + index < table, both unsigned, and 0 when not. `flag`: the other way round
        upper,         // root + add in the upper half of 64 bits: a sign or zero extension that is not finished
    };
    Kind kind = unknown;
    bool flag = false;       // constant: the upper half of an address, whose lower half is still to come
    bool memory = false;     // constant: read from the program's data, where it may have changed since
    uint32_t root = 0, index = 0, add = 0, table = 0;
};

// root + index < count. `weak`: only because of how the number was made (a mask, a shift); a table may have fewer entries.
struct Bound { uint32_t root = 0, index = 0, count = 0; bool weak = false; };

struct State {
    Value r[32];
    std::vector<std::pair<uint32_t, Value>> stack;       // words of the frame, by offset from the stack pointer that the function was entered with
    std::vector<Bound> bounds;                           // the newest last
    bool framed = false;                                 // the function has made room on the stack, whether it is still there or not
    bool kept_ra = false;                                // the return address is on the stack or in another register
    uint32_t site = 0;                                   // where the last call on this path comes back to, 0 before the first one

    void know(const Bound& b) {
        if (bounds.size() == 64) bounds.erase(bounds.begin());       // what guards a table is close to it
        bounds.push_back(b);
    }
};

class Tracker {
public:
    explicit Tracker(const Image& image) : image_(image) {}

    State entry() const;                                 // where the function begins
    State nothing();                                     // at a place that control comes to in a way that nobody saw

    // What an instruction showed besides its result.
    struct Seen {
        bool formed = false;           // it finished an address: lui + addiu, lui + ori
        bool touched = false;          // it loaded from or stored to a known address
        bool odd = false;              // it used a register that means nothing at the start of a function
        uint32_t address = 0;          // of the first two
    };
    Seen step(State& s, const Instruction& i);           // any instruction but a branch or a jump
    static bool odd(const State& s, const Instruction& i);
    void link(State& s, unsigned reg, uint32_t back) const;       // what a call writes before its delay slot runs
    void called(State& s);                               // the registers that a call leaves with something else in them

    // What a conditional branch says about a number: `bound` holds on the taken path when `when_taken`, else on the other one.
    struct Test { bool known = false, when_taken = false; Bound bound; };
    static Test test(const State& s, const Instruction& branch);

    static bool return_address(const Value& v) { return v.kind == Value::unknown && v.root == 31 && v.add == 0; }

private:
    Value fresh() { Value v; v.root = next_++; return v; }
    Value same_as_before(uint32_t operation, const Value& operand);       // an operation with one operand gives the same number for the same operand
    Value sum(const Value& a, const Value& b);
    Value load(State& s, const Instruction& i, bool word);

    const Image& image_;
    uint32_t next_ = 32;
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, uint32_t> results_;
};

}  // namespace nue::legacy::mips::recomp::analyser
