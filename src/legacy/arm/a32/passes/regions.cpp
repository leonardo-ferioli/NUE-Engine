// Where loads and stores go, as far as one function shows it: what its registers hold is followed forwards from literals, constants and their sums. Only the cost of an
// access and the place where a block ends come from this, so a guess is good enough where the truth depends on the caller: an address with an unknown index stays in the
// memory of its base, and a call leaves r4 to r11 alone.
#include "a32/passes/passes.hpp"

#include <array>

namespace nue::legacy::arm::tool::a32 {
namespace {

struct Value {
    enum Kind : uint8_t { Unseen, Number, Around, Unknown } kind = Unseen;        // Around: somewhere in the memory that `v` is in
    uint32_t v = 0;
    bool operator==(const Value&) const = default;
    bool points() const { return (kind == Number || kind == Around) && v >> 24; }
};
using State = std::array<Value, 16>;
constexpr Value kNobodyKnows{Value::Unknown, 0};
Value number(uint32_t v) { return {Value::Number, v}; }
Value around(uint32_t v) { return {Value::Around, v & 0xFF000000}; }

Value meet(const Value& a, const Value& b) {
    if (a.kind == Value::Unseen) return b;
    if (b.kind == Value::Unseen || a == b) return a;
    return a.points() && b.points() && a.v >> 24 == b.v >> 24 ? around(a.v) : kNobodyKnows;
}

struct Follower {
    const Image& image;

    static Value of(const Instr& i, const State& s, int n) { return n == 15 ? number(i.pc_read()) : n < 0 ? kNobodyKnows : s[size_t(n)]; }
    static Value second(const Instr& i, const State& s) {               // the second operand, or the offset of a load
        if (i.has_imm) return number(i.imm);
        const Value m = of(i, s, i.rm);
        if (i.shift == Shift::None) return m;
        if (m.kind != Value::Number || i.rs >= 0) return kNobodyKnows;
        switch (i.shift) {
            case Shift::Lsl: return number(m.v << i.amount);
            case Shift::Lsr: return number(i.amount == 32 ? 0 : m.v >> i.amount);
            case Shift::Asr: return number(uint32_t(int32_t(m.v) >> (i.amount == 32 ? 31 : i.amount)));
            default: return kNobodyKnows;
        }
    }
    static Value sum(const Value& a, const Value& b, bool add) {
        if (a.kind == Value::Number && b.kind == Value::Number) return number(add ? a.v + b.v : a.v - b.v);
        if (a.points() && !b.points()) return around(a.v);
        if (b.points() && add && !a.points()) return around(b.v);
        return kNobodyKnows;
    }
    static Value address(const Instr& i, const State& s) { return sum(of(i, s, i.rn), second(i, s), i.add); }

    Value result(const Instr& i, const State& s) const {
        if (i.target != kUnknown && i.data()) return number(i.target);
        const Value b = second(i, s), a = i.op == Op::Mov || i.op == Op::Mvn ? number(0) : of(i, s, i.rn);
        switch (i.op) {
            case Op::Mov: return b;
            case Op::Add: return sum(a, b, true);
            case Op::Sub: return sum(a, b, false);
            default: break;
        }
        if (a.kind != Value::Number || b.kind != Value::Number) return i.op == Op::Orr && a.points() && !b.points() ? around(a.v) : kNobodyKnows;
        switch (i.op) {
            case Op::Mvn: return number(~b.v);
            case Op::And: return number(a.v & b.v);
            case Op::Eor: return number(a.v ^ b.v);
            case Op::Orr: return number(a.v | b.v);
            case Op::Bic: return number(a.v & ~b.v);
            case Op::Rsb: return number(b.v - a.v);
            default: return kNobodyKnows;
        }
    }
    void step(const Instr& i, const Transfer& t, State& s) const {
        const State old = s;
        const auto forget = [&](int n) { if (n >= 0 && n < 15) s[size_t(n)] = kNobodyKnows; };
        if (i.data()) {
            if (i.rd >= 0 && i.rd < 15) s[size_t(i.rd)] = result(i, old);
        } else if (i.loads() || i.stores()) {
            if (i.writeback && i.rn < 15) s[size_t(i.rn)] = address(i, old);
            if (i.loads()) {
                forget(i.rd);
                forget(i.rd2);
                if (i.op == Op::Ldr && i.rd < 15 && i.target != kUnknown && image.constant(i.target, 4)) s[size_t(i.rd)] = number(image.read(i.target, 4));
            }
        } else if (i.op == Op::Ldm || i.op == Op::Stm) {
            if (i.op == Op::Ldm) for (int n = 0; n < 15; ++n) if (i.list >> n & 1) forget(n);
            if (i.writeback && !(i.op == Op::Ldm && (i.list >> i.rn & 1))) s[size_t(i.rn)] = old[size_t(i.rn)].points() ? around(old[size_t(i.rn)].v) : kNobodyKnows;
        } else {
            forget(i.rd);
            forget(i.rd2);
        }
        if (t.kind == Transfer::Call || i.op == Op::Svc) for (const int n : {0, 1, 2, 3, 12, 14}) forget(n);
        if (i.cond != kAlways) for (size_t n = 0; n < 15; ++n) s[n] = meet(s[n], old[n]);
    }
};

int region(const Instr& i, const Follower& follower, const State& s) {
    const bool single = i.loads() || i.stores();
    if (single && i.target != kUnknown) return int(i.target >> 24);
    if (i.rn == 13) return kStackRegion;
    const Value a = single ? follower.address(i, s) : Follower::of(i, s, i.rn);
    return a.kind == Value::Number || a.kind == Value::Around ? int(a.v >> 24) : kUnknownRegion;
}

}  // namespace

std::map<uint32_t, int> regions(const CodeFunction& function, const Image& image) {
    const Follower follower{image};
    std::map<uint32_t, State> before;
    State start;
    start.fill(kNobodyKnows);
    before[function.key & ~1u] = start;
    for (const uint32_t key : function.landings) before[key & ~1u] = start;
    // A register only ever goes from unseen over a number and a neighbourhood to unknown, so this ends.
    for (bool again = true; again;) {
        again = false;
        for (const auto& [pc, i] : function.code) {
            const auto it = before.find(pc);
            if (it == before.end()) continue;
            const Transfer t = transfer(function, i, image);
            State s = it->second;
            follower.step(i, t, s);
            const auto arrive = [&](uint32_t key) {
                if (!function.code.count(key & ~1u)) return;
                State& there = before[key & ~1u];
                for (size_t n = 0; n < 16; ++n) if (const Value v = meet(there[n], s[n]); !(v == there[n])) { there[n] = v; again = true; }
            };
            if (t.kind == Transfer::Jump && t.target != kUnknown) arrive(t.target);
            if (t.targets) for (const uint32_t key : *t.targets) arrive(key);
            if (t.kind == Transfer::Call) arrive(t.back);
            if (falls(i, t)) arrive(i.end());
        }
    }
    std::map<uint32_t, int> out;
    for (const auto& [pc, i] : function.code) {
        if (!i.loads() && !i.stores() && i.op != Op::Ldm && i.op != Op::Stm && i.op != Op::Swp && i.op != Op::Swpb) continue;
        const auto it = before.find(pc);
        out[pc] = it == before.end() ? kUnknownRegion : region(i, follower, it->second);
    }
    return out;
}

}  // namespace nue::legacy::arm::tool::a32
