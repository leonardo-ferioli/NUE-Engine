// What a register holds, as an expression over what the registers held at the top of a way: `x9 = image+0x4000 + (sx([image+0x5000 + (lo(x0) << 2)]))`. Two values are the
// same exactly when they are the same node, so copies and extensions that a compiler puts in between compare equal. 32-bit and 64-bit views are kept in one form
// (lo(zx(e)) is e, `uxtw` and `and #0xffffffff` are both zx(lo(e))).
//
// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt). Changed:
// nodes are shared instead of compared, so that an evaluation visits each once; sums with constants are folded; a depth limit; the image has an address of its own.
#pragma once
#include "a64/analyse/memory.hpp"

#include <deque>
#include <string>
#include <unordered_set>

namespace nue::legacy::arm::tool::a64::find {

enum class Op : uint8_t {
    Const,                          // value
    Entry,                          // what register `value` held at the top of the way
    Unknown,                        // something, number `value`
    Named, NamedLow,                // what the instruction at `value` last wrote to register `a`: all 64 bits, or the low 32
    Low,                            // the low 32 bits of x
    Zero, Sign,                     // the 32-bit x extended to 64
    Add, Sub, And, Orr, Eor, Bic, Orn, Eon,     // x, y with `size` bits
    Lsl, Lsr, Asr, Ror,             // x by `value`
    Narrow,                         // the low `a` bits of x, extended to `size` (`sign`: with their sign)
    Field,                          // ubfm, sbfm (`sign`) of x: immr `a`, imms `b`
    Insert,                         // bfm: into x from y
    Load,                           // `a` bytes at x (`sign`), extended to `size`; `value`: how often memory had changed before
    Select,                         // csel: x when condition `a` holds for the flags z, else y
    OneOf,                          // register `a` held one of `set`
    // flags
    SetAdd, SetSub,                 // of x + y, x - y
    SetLogic,                       // of the result x
    SetIf,                          // ccmp (`sign`: ccmn): x with y when `a` holds for the flags z, else `b`
};

struct Node {
    Op op = Op::Const;
    uint8_t size = 64, a = 0, b = 0;
    bool sign = false;
    uint16_t depth = 0;
    uint64_t value = 0;
    const Node* x = nullptr;
    const Node* y = nullptr;
    const Node* z = nullptr;
    const std::vector<uint64_t>* set = nullptr;             // sorted

    mutable uint32_t valued = 0, seen = 0;                  // the evaluation and the visit that were here last
    mutable bool known = false;
    mutable uint64_t memo = 0;

    bool constant() const { return op == Op::Const; }
    bool leaf() const { return op <= Op::NamedLow; }
};
using Value = const Node*;

constexpr uint64_t ones(uint32_t bits) { return bits >= 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1; }
constexpr uint64_t extended(uint64_t v, uint32_t bits) { return uint64_t(int64_t(v << (64 - bits)) >> (64 - bits)); }

// The arithmetic itself, on numbers.
uint64_t apply(Op op, uint32_t size, uint64_t x, uint64_t y);                               // Add to Ror
uint64_t field(uint32_t size, bool sign, uint32_t immr, uint32_t imms, uint64_t v);         // ubfm, sbfm
uint64_t insert(uint32_t size, uint32_t immr, uint32_t imms, uint64_t into, uint64_t v);    // bfm

class Pool {
public:
    Value constant(uint64_t v, uint32_t size = 64) { return leaf(Op::Const, v & ones(size)); }
    Value entry(uint32_t r) { return leaf(Op::Entry, r); }
    Value unknown() { return leaf(Op::Unknown, ++unknowns_); }
    Value named(uint32_t offset, uint32_t r, bool low) { return leaf(low ? Op::NamedLow : Op::Named, offset, r); }
    Value low(Value e);
    Value zero(Value e);
    Value sign(Value e);
    Value binary(Op op, uint32_t size, Value x, Value y);
    Value shift(Op op, uint32_t size, Value x, uint32_t by);
    Value bits(uint32_t size, bool sign, uint32_t immr, uint32_t imms, Value x);
    Value inserted(uint32_t size, uint32_t immr, uint32_t imms, Value into, Value x);
    Value extend(Value e, uint32_t option, uint32_t size);                                  // an extended-register operand
    Value load(uint32_t bytes, bool sign, uint32_t size, Value address, uint32_t epoch);
    Value narrow(uint32_t bits, bool sign, uint32_t size, Value x);
    Value select(uint32_t size, Value x, Value y, uint32_t condition, Value flags);
    Value one_of(uint32_t r, std::vector<uint64_t> values);
    Value flags(Op op, uint32_t size, Value x, Value y);
    Value flags_if(uint32_t size, Value x, Value y, bool add, uint32_t condition, uint32_t nzcv, Value before);

    // Every node of e once, e first. Leaves too.
    template <class F> void visit(Value e, F&& each) const { ++visits_; walk(e, each); }
    uint32_t next_evaluation() const { return ++evaluations_; }
    size_t nodes() const { return nodes_.size(); }
    void clear();
private:
    struct Hash { size_t operator()(Value n) const; };
    struct Same { bool operator()(Value a, Value b) const; };
    Value leaf(Op op, uint64_t v, uint32_t a = 0) { Node n; n.op = op; n.value = v; n.a = uint8_t(a); return share(n); }
    Value share(Node n);
    template <class F> void walk(Value e, F& each) const {
        if (!e || e->seen == visits_) return;
        e->seen = visits_;
        each(e);
        walk(e->x, each);
        walk(e->y, each);
        walk(e->z, each);
    }
    std::deque<Node> nodes_;
    std::unordered_set<Value, Hash, Same> known_;
    std::deque<std::vector<uint64_t>> sets_;
    uint64_t unknowns_ = 0;
    mutable uint32_t visits_ = 0, evaluations_ = 0;
};

std::string shown(Value v);         // for messages and for whoever debugs this

}  // namespace nue::legacy::arm::tool::a64::find
