// What each instruction makes of the values. An instruction that is not followed leaves something new in the registers that it writes, never an old value.
#include "a32/analyse/state.hpp"

#include <algorithm>
#include <bit>
#include <utility>

namespace nue::legacy::arm::tool::a32 {
namespace {
using Kind = Expr::Kind;

uint32_t width(Op op) {
    switch (op) {
        case Op::Ldrb: case Op::Ldrsb: case Op::Strb: return 1;
        case Op::Ldrh: case Op::Ldrsh: case Op::Strh: return 2;
        default: return 4;
    }
}
Kind shift_kind(Shift s) { return s == Shift::Lsl ? Kind::Lsl : s == Shift::Lsr ? Kind::Lsr : s == Shift::Asr ? Kind::Asr : Kind::Ror; }
void forget_flags(State& s) { s.flags = {}; s.possible = 0xFFFF; }
}  // namespace

Machine::Machine(const Image& i) : image(i) {
    for (const Pointer& p : image.program().pointers) pointers_.emplace(uint32_t(p.at), uint32_t(p.target));
    for (const Import& x : image.program().imports) imports_.emplace(uint32_t(x.slot), true);
}
State Machine::entry() {
    State s;
    for (int n = 0; n < 15; ++n) s.r[size_t(n)] = pool.leaf(Origin::Entry, 0, n);
    return s;
}
State Machine::unknown(uint32_t at) {
    State s;
    for (int n = 0; n < 15; ++n) s.r[size_t(n)] = pool.leaf(Origin::Met, at, n);
    return s;
}
Value Machine::reg(const State& s, const Instr& i, int n, uint32_t extra) {
    if (n < 0) return nullptr;
    return n == 15 ? pool.constant(i.pc_read() + extra, true) : s.r[size_t(n)];
}
Value Machine::operand(const State& s, const Instr& i) {
    if (i.has_imm) return pool.constant(i.imm);
    if (i.rm < 0 || i.shift == Shift::Rrx) return nullptr;
    const Value m = reg(s, i, i.rm, i.rs >= 0 ? 4 : 0);
    if (i.shift == Shift::None) return m;
    return pool.make(shift_kind(i.shift), m, i.rs >= 0 ? reg(s, i, i.rs) : pool.constant(i.amount));
}

// ---- memory
Place Machine::split(Value address) {
    if (!address) return {};
    if (address->constant()) return {nullptr, int32_t(address->number())};
    if (address->kind == Kind::Add && address->b->constant()) return {address->a, int32_t(address->b->number())};
    return {address, 0};
}
bool Machine::on_stack(Value v) {
    if (!v || v->constant()) return false;
    if (v->kind == Kind::Leaf) return register_of(v) == 13;
    return on_stack(v->a) || (v->b && on_stack(v->b));
}
bool Machine::tabular(uint32_t address, uint32_t bytes) const {
    if (address % bytes || imports_.count(address & ~3u)) return false;
    const Segment* const s = image.program().find(address);
    return s && (s->execute || !s->write) && !image.program().bytes(address, bytes).empty();
}
Value Machine::memory(uint32_t address, uint32_t bytes, bool sign, bool literal) {
    if (address % bytes || imports_.count(address & ~3u)) return nullptr;
    if (const auto p = pointers_.find(address & ~3u); p != pointers_.end()) return bytes == 4 ? pool.constant(p->second, true) : nullptr;
    if (!image.constant(address, bytes) && !(literal && !image.program().bytes(address, bytes).empty()) && !(trust && tabular(address, bytes))) return nullptr;
    if (reads) (*reads)[address] = bytes;
    uint32_t v = image.read(address, bytes);
    if (sign) v = bytes == 1 ? uint32_t(int32_t(int8_t(v))) : uint32_t(int32_t(int16_t(v)));
    return pool.constant(v);
}
Value Machine::load(const State& s, Value address, uint32_t bytes, bool sign, const Instr& i, int rd) {
    const Value fresh = pool.leaf(i.rn == 13 && i.writeback ? Origin::Popped : Origin::Made, i.pc, rd);
    if (!address) return fresh;
    if (address->constant()) {
        const Value v = memory(address->number(), bytes, sign, i.target != kUnknown);
        return v ? v : fresh;
    }
    const Place at = split(address);
    if (on_stack(at.base)) {
        if (bytes != 4) return fresh;
        for (const Slot& slot : s.stack) if (slot.base == at.base && slot.offset == at.offset) return slot.value;
        return is_leaf(at.base, Origin::Entry, 13) && at.offset >= 0 ? pool.leaf(Origin::Caller, uint32_t(at.offset), 0) : fresh;
    }
    // A table: a constant address and something added to it. In a relocatable program a small number is an offset, unless a relocation or pc made it.
    if (address->kind != Kind::Add || !address->b->constant() || !tabular(address->b->number() & ~3u, 4)) return fresh;
    if (image.program().relocatable && !address->b->place()) return fresh;
    const Value v = pool.load(address, bytes, sign);
    return v ? v : fresh;
}
void Machine::store(State& s, Value address, Value v, uint32_t bytes) {
    constexpr size_t kSlots = 48;
    const Place at = split(address);
    if (address && on_stack(at.base)) {
        const auto old = std::find_if(s.stack.begin(), s.stack.end(), [&](const Slot& x) { return x.base == at.base && x.offset == (at.offset & ~3); });
        if (old != s.stack.end()) s.stack.erase(old);
        if (bytes != 4 || !v) return;
        // A large frame fills with values that nobody asks for. What came with the call and constants stay welcome: they decide what a jump is.
        const bool wanted = v->constant() || (v->kind == Kind::Leaf && origin_of(v) == Origin::Entry);
        if (s.stack.size() < kSlots || (wanted && s.stack.size() < 2 * kSlots)) s.stack.push_back({at.base, at.offset, v});
        return;
    }
    if (!v) return;
    if (is_leaf(v, Origin::Entry, 14)) effects.link = true;
    if (on_stack(v)) effects.stack = true;
    if (v->place()) effects.places.push_back(v->number());
}

// ---- instructions
Value Machine::data(State& s, const Instr& i) {
    const uint32_t extra = i.rs >= 0 ? 4 : 0;                                           // pc reads 4 further beside a shift by register
    const Value a = reg(s, i, i.rn, extra), b = operand(s, i);
    Value v = nullptr;
    if (i.target != kUnknown) v = pool.constant(i.target, true);
    else switch (i.op) {
        case Op::And: case Op::Tst: v = pool.make(Kind::And, a, b); break;
        case Op::Eor: case Op::Teq: v = pool.make(Kind::Xor, a, b); break;
        case Op::Sub: case Op::Cmp: v = pool.make(Kind::Sub, a, b); break;
        case Op::Rsb: v = pool.make(Kind::Sub, b, a); break;
        case Op::Add: case Op::Cmn: v = pool.make(Kind::Add, a, b); break;
        case Op::Orr: v = pool.make(Kind::Or, a, b); break;
        case Op::Mov: v = b; break;
        case Op::Bic: v = pool.make(Kind::And, a, pool.make(Kind::Xor, b, pool.constant(~0u))); break;
        case Op::Mvn: v = pool.make(Kind::Xor, b, pool.constant(~0u)); break;
        default: break;                                                                 // with carry
    }
    if (!v && !i.compares()) v = pool.leaf(Origin::Made, i.pc, i.rd);
    if (i.s || i.compares()) {
        forget_flags(s);
        s.flags.result = v;
        if (a && b && (i.op == Op::Cmp || i.op == Op::Sub)) { s.flags.a = a; s.flags.b = b; }
        if (a && b && i.op == Op::Rsb) { s.flags.a = b; s.flags.b = a; }
    }
    if (i.compares()) return nullptr;
    if (i.rd == 15) return v;
    s.r[size_t(i.rd)] = v;
    return nullptr;
}
Value Machine::single(State& s, const Instr& i) {
    const uint32_t bytes = width(i.op);
    const bool sign = i.op == Op::Ldrsb || i.op == Op::Ldrsh, pair = i.rd2 >= 0;
    const Value base = i.rn == 15 ? pool.constant(i.thumb ? i.pc_read() & ~3u : i.pc_read(), true) : reg(s, i, i.rn);
    const Value moved = i.target != kUnknown ? pool.constant(i.target, true) : pool.make(i.add ? Kind::Add : Kind::Sub, base, operand(s, i));
    const Value address = i.pre ? moved : base, second = pair ? pool.make(Kind::Add, address, pool.constant(4)) : nullptr;
    if (i.stores()) {
        store(s, address, bytes == 4 ? reg(s, i, i.rd, i.thumb ? 0 : 4) : nullptr, bytes);
        if (pair) store(s, second, reg(s, i, i.rd2), 4);
    }
    Value first = nullptr, other = nullptr;
    if (i.loads()) {
        first = load(s, address, bytes, sign, i, i.rd);
        if (pair) other = load(s, second, 4, false, i, i.rd2);
    }
    if (i.writeback && i.rn < 15) s.r[size_t(i.rn)] = moved ? moved : pool.leaf(Origin::Made, i.pc, i.rn);
    if (!i.loads()) return nullptr;
    if (pair && i.rd2 < 15) s.r[size_t(i.rd2)] = other;
    if (i.rd == 15) return first;
    s.r[size_t(i.rd)] = first;
    return nullptr;
}
Value Machine::block(State& s, const Instr& i) {
    const uint32_t bytes = uint32_t(std::popcount(i.list)) * 4;
    const bool loads = i.op == Op::Ldm, of_user = i.user && !(loads && i.list >> 15);
    const Value base = reg(s, i, i.rn), moved = pool.make(i.add ? Kind::Add : Kind::Sub, base, pool.constant(bytes));
    uint32_t offset = i.add ? (i.pre ? 4 : 0) : (i.pre ? 0u - bytes : 4 - bytes);
    std::array<Value, 16> loaded{};
    for (int n = 0; n < 16; ++n) {
        if (!(i.list >> n & 1)) continue;
        const Value address = pool.make(Kind::Add, base, pool.constant(offset));
        if (loads) loaded[size_t(n)] = load(s, address, 4, false, i, n);
        else store(s, address, of_user && n >= 13 ? nullptr : reg(s, i, n, i.thumb ? 0 : 4), 4);       // the banked ones belong to user mode
        offset += 4;
    }
    if (i.writeback && !(loads && i.list >> i.rn & 1)) s.r[size_t(i.rn)] = moved ? moved : pool.leaf(Origin::Made, i.pc, i.rn);
    if (!loads) return nullptr;
    for (int n = 0; n < (of_user ? 13 : 15); ++n) if (i.list >> n & 1) s.r[size_t(n)] = loaded[size_t(n)];
    return loaded[15];
}
void Machine::call(State& s, uint32_t pc) {
    for (const int n : {0, 1, 2, 3, 12, 14}) s.r[size_t(n)] = pool.leaf(Origin::Made, pc, n);
    forget_flags(s);
    const Place sp = split(s.r[13]);
    std::erase_if(s.stack, [&](const Slot& x) { return x.base == sp.base && x.offset < sp.offset; });          // the callee's now
}
void Machine::other(State& s, const Instr& i) {
    const auto lose = [&](int n) { if (n >= 0 && n < 15) s.r[size_t(n)] = pool.leaf(Origin::Made, i.pc, n); };
    const auto extend = [&](uint32_t bits, bool sign) {
        const Value m = i.rn < 0 && i.rotate == 0 ? reg(s, i, i.rm) : nullptr, n = pool.constant(32 - bits);
        const Value v = sign ? pool.make(Kind::Asr, pool.make(Kind::Lsl, m, n), n) : pool.make(Kind::And, m, pool.constant(~0u >> (32 - bits)));
        if (v && i.rd >= 0 && i.rd < 15) s.r[size_t(i.rd)] = v;
        else lose(i.rd);
    };
    switch (i.op) {
        case Op::Nop: case Op::Pld: case Op::Mcr: case Op::Mcrr: case Op::Cdp: case Op::Vmsr: case Op::VmovFromCore: case Op::VmovPairFromCore: case Op::Undefined: case Op::Bkpt: break;
        case Op::Uxtb: extend(8, false); break;
        case Op::Uxth: extend(16, false); break;
        case Op::Sxtb: extend(8, true); break;
        case Op::Sxth: extend(16, true); break;
        case Op::Svc:                                                                   // the console answers in the first registers: up to r5 on the Nintendo 3DS
            for (const int n : {0, 1, 2, 3, 4, 5, 12}) lose(n);
            forget_flags(s);
            break;
        case Op::Msr: case Op::Cps:
            if (i.op == Op::Cps ? i.has_imm : !i.saved && (i.fields & 1)) { lose(13); lose(14); }      // perhaps another mode, with registers of its own
            if (i.op == Op::Msr && !i.saved && (i.fields & 8)) forget_flags(s);
            break;
        default:
            lose(i.rd);
            lose(i.rd2);
            break;
    }
    if (i.s) forget_flags(s);
    if (i.writeback && i.rn >= 0 && i.rn < 15) {                                        // vldm, vstm, ldc, stc, srs
        const Value v = i.op == Op::Vldm || i.op == Op::Vstm ? pool.make(i.add ? Kind::Add : Kind::Sub, reg(s, i, i.rn), pool.constant(i.imm)) : nullptr;
        if (v) s.r[size_t(i.rn)] = v;
        else lose(i.rn);
    }
}
Value Machine::step(State& s, const Instr& i) {
    if (i.data()) return data(s, i);
    if (i.loads() || i.stores()) return single(s, i);
    switch (i.op) {
        case Op::Ldm: case Op::Stm: return block(s, i);
        case Op::Bx: return i.rm == 15 ? pool.constant(i.pc_read() & ~3u, true) : reg(s, i, i.rm);
        case Op::B: return pool.constant(i.target, true);
        case Op::Bl: case Op::Blx: case Op::BlSecond: case Op::BlxSecond: call(s, i.pc); return nullptr;
        case Op::BlFirst: s.r[14] = pool.constant(i.imm, true); return nullptr;
        default: other(s, i); return nullptr;
    }
}
void Machine::run(State& s, const Instr& i) {
    switch (holds(s, i.cond)) {
        case Holds::Never: return;
        case Holds::Always: step(s, i); return;
        case Holds::Maybe: break;
    }
    State stays = s;
    assume(s, i.cond);
    step(s, i);
    assume(stays, i.cond ^ 1u);
    const std::array<Value, 15> made = s.r;
    join(s, stays, i.pc, Origin::Either);
    for (size_t n = 0; n < made.size(); ++n) {
        if (made[n] == stays.r[n] || !is_leaf(s.r[n], Origin::Either, int(n))) continue;
        std::set<uint32_t> places;
        for (const Value v : {made[n], stays.r[n]}) {
            if (v->constant() && address(v)) places.insert(v->number());
            else if (const auto known = either.find(v); known != either.end()) places.insert(known->second.begin(), known->second.end());
        }
        if (places.empty()) either.erase(s.r[n]);
        else either[s.r[n]] = std::move(places);
    }
}

// ---- where ways meet
bool Machine::address(Value v) const {
    return v->kind == Kind::Choice || (v->constant() && image.code(v->number() & ~1u) && (v->place() || !image.program().relocatable));
}
bool Machine::join(State& s, const State& o, uint32_t at, Origin origin) {
    bool changed = false;
    // One of two code addresses is worth remembering: `ldreq r3, =this; ldrne r3, =that; bx r3`.
    for (size_t n = 0; n < s.r.size(); ++n) {
        if (s.r[n] == o.r[n]) continue;
        Value v = address(s.r[n]) && address(o.r[n]) ? pool.choice(s.r[n], o.r[n]) : nullptr;
        if (!v) v = pool.leaf(origin, at, int(n));
        changed |= v != s.r[n];
        s.r[n] = v;
    }
    const size_t slots = s.stack.size(), facts = s.facts.size();
    std::erase_if(s.stack, [&](const Slot& x) { return std::none_of(o.stack.begin(), o.stack.end(), [&](const Slot& y) { return y.base == x.base && y.offset == x.offset && y.value == x.value; }); });
    std::vector<Fact> both;
    for (const Fact& x : s.facts) {
        const auto y = std::find_if(o.facts.begin(), o.facts.end(), [&](const Fact& f) { return f.value == x.value; });
        if (y == o.facts.end()) continue;
        Fact f = x;
        f.range.join(y->range);
        changed |= !(f.range == x.range);
        if (!(f.range == Bounds{})) both.push_back(f);
    }
    s.facts = std::move(both);
    changed |= slots != s.stack.size() || facts != s.facts.size();
    if (!(s.flags == o.flags) && !(s.flags == Flags{})) { s.flags = {}; changed = true; }
    const uint16_t possible = uint16_t(s.possible | o.possible);
    changed |= possible != s.possible;
    s.possible = possible;
    return changed;
}

// ---- tables
std::optional<uint32_t> Machine::evaluate(Value v, Value index, uint32_t number, Reads* done) const {
    if (v == index) return number;
    switch (v->kind) {
        case Kind::Constant: return v->number();
        case Kind::Leaf: case Kind::Choice: return std::nullopt;
        case Kind::Load: {
            const std::optional<uint32_t> at = evaluate(v->a, index, number, done);
            if (!at || !tabular(*at, v->bytes)) return std::nullopt;
            if (done) (*done)[*at] = v->bytes;
            if (const auto p = pointers_.find(*at & ~3u); p != pointers_.end()) return v->bytes == 4 ? std::optional<uint32_t>(p->second) : std::nullopt;
            const uint32_t x = image.read(*at, v->bytes);
            if (!v->sign) return x;
            return v->bytes == 1 ? uint32_t(int32_t(int8_t(x))) : uint32_t(int32_t(int16_t(x)));
        }
        default: break;
    }
    const std::optional<uint32_t> a = evaluate(v->a, index, number, done), b = a ? evaluate(v->b, index, number, done) : std::nullopt;
    if (!b) return std::nullopt;
    return compute(v->kind, *a, *b);
}

}  // namespace nue::legacy::arm::tool::a32
