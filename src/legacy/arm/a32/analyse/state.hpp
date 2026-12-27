// The registers, the stack and the flags at one place of a function, as values: what an instruction makes of them, what a condition says about them, and what is left
// where two ways meet. Everything that decides whether a jump is a return, a call or a switch reads this.
//
// The idea of following constants through straight code is ndskit's (recomp/discover.py; MIT, Copyright (c) 2026 Samuele Voltan, commit 3d7135b; licenses/ndskit-MIT.txt).
// Here values are expressions, they survive the places where ways meet, and a comparison is a fact about a value and not about a register.
#pragma once
#include "a32/analyse/function.hpp"
#include "a32/analyse/values.hpp"

#include <array>
#include <optional>
#include <unordered_map>

namespace nue::legacy::arm::tool::a32 {

struct Bounds {                          // the numbers that a value can be, seen without a sign and with one
    uint32_t low = 0, high = 0xFFFFFFFF;
    int32_t least = INT32_MIN, most = INT32_MAX;
    void meet(const Bounds& o);          // both are true
    void join(const Bounds& o);          // one of them is
    void settle();                      // what each side says about the other
    uint64_t count() const;             // of numbers, by the side that has fewer; 0: none
    uint32_t start() const;             // of that side
    bool operator==(const Bounds&) const = default;
};

struct Slot { Value base = nullptr; int32_t offset = 0; Value value = nullptr; };              // a word on the stack, at base + offset
struct Fact { Value value = nullptr; Bounds range; };
struct Flags {                          // what N, Z, C and V were made from
    Value a = nullptr, b = nullptr;     // a - b, when it was that
    Value result = nullptr;             // N and Z are those of this
    bool operator==(const Flags&) const = default;
};
struct State {
    std::array<Value, 15> r{};
    std::vector<Slot> stack;
    std::vector<Fact> facts;
    Flags flags;
    uint16_t possible = 0xFFFF;         // bit n: the flags can be n, as NZCV
};
struct Place { Value base = nullptr; int32_t offset = 0; };             // of an address: what is not a constant in it (null: nothing), and the rest

enum class Holds : uint8_t { Never, Maybe, Always };
using Reads = std::map<uint32_t, uint32_t>;                             // address, bytes

struct Effects {                        // what instructions did outside the function's own stack
    bool link = false;                  // stored the function's return address
    bool stack = false;                 // stored a stack pointer
    std::vector<uint32_t> places;       // addresses of the program that they stored
};

class Machine {
public:
    explicit Machine(const Image& image);
    const Image& image;
    Pool pool;
    Effects effects;                    // of everything since they were last taken away
    bool trust = false;                 // tables in code count as constant even where the program could write to it
    Reads* reads = nullptr;             // where loads that were done leave a note
    std::unordered_map<Value, std::set<uint32_t>> either;               // of values that depend on a condition, the addresses of code among them: `addhs r4, pc, #a; addlo r4, pc, #b`

    State entry();                                                      // where the function begins
    State unknown(uint32_t at);                                         // a place that the guest comes back to
    Value reg(const State& s, const Instr& i, int n, uint32_t extra = 0);

    Holds holds(const State& s, uint32_t cond) const;
    void assume(State& s, uint32_t cond);                               // the condition holds
    Value step(State& s, const Instr& i);                               // the instruction, whose condition holds. Returns what goes to pc when it writes there
    void run(State& s, const Instr& i);                                 // the same with its condition, for one that does not write pc
    void call(State& s, uint32_t pc);                                   // what a callee leaves
    bool join(State& s, const State& other, uint32_t at, Origin origin = Origin::Met);     // did `s` change?

    Bounds range(const State& s, Value v) const;
    // A value once `index` is `number`. Loads read tables; nothing when one leads nowhere.
    std::optional<uint32_t> evaluate(Value v, Value index, uint32_t number, Reads* done = nullptr) const;
    bool tabular(uint32_t address, uint32_t bytes) const;               // a table can be here: in the file, not aligned wrongly, not written to or in code
    static Place split(Value address);
    static bool on_stack(Value v);                                      // made from a stack pointer
    void forget() { pool.clear(); either.clear(); effects = {}; }

private:
    bool address(Value v) const;                                        // of code of the program, or one of a few
    Value operand(const State& s, const Instr& i);
    Value data(State& s, const Instr& i);
    Value single(State& s, const Instr& i);
    Value block(State& s, const Instr& i);
    void other(State& s, const Instr& i);
    Value load(const State& s, Value address, uint32_t bytes, bool sign, const Instr& i, int rd);
    Value memory(uint32_t address, uint32_t bytes, bool sign, bool literal);
    void store(State& s, Value address, Value v, uint32_t bytes);
    void fact(State& s, Value v, const Bounds& r);

    std::unordered_map<uint32_t, uint32_t> pointers_;                   // the loader's words that hold addresses: address, target
    std::unordered_map<uint32_t, bool> imports_;
};

uint16_t condition_mask(uint32_t cond);                                 // the flags for which it holds, as State::possible

}  // namespace nue::legacy::arm::tool::a32
