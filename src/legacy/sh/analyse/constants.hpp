// What registers hold, followed forward over a whole function: numbers that are known (literals, mova, mov #imm, and what is computed from them), and for the rest where a number came from: "4 times what r4 was, plus
// 0x8C012344", "the 16 bits at that address, with their sign". A call through a register that was loaded a hundred instructions before is followed with the first kind, a jump table is recognised by the second
// (tables.hpp), whatever order the compiler put the instructions in and whatever registers it chose.
//
// A call destroys r0 to r7 and leaves r8 to r15 and the function's own part of the stack: the convention of both compilers, not a law. Nothing here has to be right: every use of a value is checked again when the
// program runs. That is also why a write of SR, which could change the bank of r0 to r7, changes nothing here.
#pragma once

#include "analyse/walk.hpp"

#include <optional>

namespace nue::legacy::sh::recomp::discovery {

// offset + scale * what `symbol` stands for, modulo 2^32. Without a symbol: the number `offset`.
struct Value {
    uint32_t symbol = 0, scale = 0, offset = 0;
    bool known() const { return symbol == 0; }
    bool operator==(const Value&) const = default;
};
inline Value number(uint32_t v) { return {0, 0, v}; }
inline Value plus(Value v, uint32_t n) { v.offset += n; return v; }
inline Value times(Value v, uint32_t n) { v.scale *= n; v.offset *= n; return v.scale ? v : number(v.offset); }

// Something that is not known when the code is translated, by where it comes from.
struct Symbol {
    enum Kind : uint8_t {
        opaque,
        load,                  // `bits` bits at the address `from`
        masked,                // some of the bits of `mask`, whatever they were taken from
        widened,               // the low `bits` bits of `from`, with or without their sign
        choice                 // one of `numbers`: where two ways through the function meet
    } kind = opaque;
    uint8_t bits = 32;
    bool is_signed = false;
    uint32_t mask = 0;
    Value from;
    std::vector<uint32_t> numbers;
};

struct State {
    static constexpr unsigned kGbr = 16, kMacl = 17, kRegisters = 18;
    std::array<Value, kRegisters> r{};
    struct Word { Value address; uint8_t bytes = 0; Value value; bool operator==(const Word&) const = default; };
    std::vector<Word> memory;                // what the function stored, by where. Its stack mostly
    struct Compare {                         // T is "n is at least (above, ...) m", as the instruction has them
        enum Kind : uint8_t { none, hs, hi, ge, gt } kind = none;
        Value n, m;
        bool operator==(const Compare&) const = default;
    } t;
    // offset + scale * symbol is `most` at most: a comparison that the program came past says so.
    struct Limit { uint32_t symbol = 0, scale = 0, offset = 0, most = 0; };
    std::vector<Limit> limits;

    const Limit* limit_of(uint32_t symbol) const { for (const Limit& l : limits) if (l.symbol == symbol) return &l; return nullptr; }
};

class Constants {
public:
    Constants(const SectionMap& map, const Walk& walk) : map_(map), walk_(walk) {}

    void run();                              // until nothing changes

    // Then goes over every instruction once, with what is known before it.
    struct Observer {
        virtual ~Observer() = default;
        // `branch`: null, or the jump whose slot this instruction is. A jump comes before its slot, with what it reads.
        virtual void instruction(const State&, const Instruction&, const Instruction* /*branch*/) {}
        virtual void leaves(uint32_t /*function*/, const State&) {}                                         // goes on in another function
        virtual void arrives(const State&, const Instruction& /*jump*/) {}                                  // one of the ways to a `jmp` or `braf` that lines meet at
    };
    void observe(Observer& observer);

    // Good until the next instruction is looked at.
    const Symbol& symbol(uint32_t id) const { return symbols_[id]; }
    static constexpr uint32_t kLost = 1;     // the symbol of an address that is the sum of two unknown ones: never the same as another
    // Bits that can be set in a value; all of them when nothing is known.
    uint32_t possible_bits(Value v) const;
    // Where an instruction loads from or stores to, and how many bytes; nothing when it does neither.
    struct Access { Value address; uint8_t bytes = 0; bool store = false; };
    static std::optional<Access> access(const State& s, const Instruction& i);
    // What the function itself put at an address.
    static const Value* remembered(const State& s, Value address, uint8_t bytes);

private:
    void line(uint32_t a, State s, Observer* observer);
    void meet(uint32_t a, const State& s);
    bool join(Value& x, Value y, uint32_t a, unsigned which);
    void go_on(uint32_t to, const State& s, Observer* observer);
    State stranger(uint32_t a);              // nothing is known of any register
    void called(State& s, uint32_t a);

    uint32_t intern(uint32_t place, unsigned which);
    // A new number. Whatever still means the one that the same instruction made the last time is not known any more.
    Value define(State& s, uint32_t place, unsigned which, Symbol what);
    Value unknown(State& s, uint32_t place, unsigned which) { return define(s, place, which, Symbol{}); }

    // constants_step.cpp: one instruction that is not a jump. `branch`: the jump whose slot it is.
    void step(State& s, const Instruction& i, const Instruction* branch);
    bool step_memory(State& s, const Instruction& i);
    void store(State& s, const Access& where, Value value) const;
    Value only_bits(State& s, uint32_t place, unsigned which, Value v, uint32_t mask);
    Value widen(State& s, uint32_t place, unsigned which, Value v, unsigned bits, bool is_signed);
    Value right(State& s, uint32_t place, unsigned which, Value v, unsigned by);

    const SectionMap& map_;
    const Walk& walk_;
    std::vector<Symbol> symbols_;
    std::map<uint64_t, uint32_t> ids_;
    std::map<uint32_t, State> at_;           // where lines meet
    std::set<uint32_t> fallen_into_;
    std::set<uint32_t> waiting_;
};

}  // namespace nue::legacy::sh::recomp::discovery
