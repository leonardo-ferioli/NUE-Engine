#include "analyse/values.hpp"

namespace nue::legacy::cell_spu::tool {
using isa::Insn;
using isa::Op;
using isa::Shape;

namespace {
Value known(uint32_t n) { return {Value::Number, 0, n, 0}; }
Value turned(uint32_t address, uint32_t bytes) { return {Value::Quad, 0, (address & kQuadMask) | ((address + bytes) & 15), 0}; }

Value loaded(const Value& a, const Value& b) {              // a quadword from a + b
    if (a.kind == Value::Number && b.kind == Value::Number) return {Value::Quad, 0, (a.number + b.number) & kQuadMask, 0};
    if (a.kind == Value::Near && b.kind == Value::Near) return {};
    if (a.kind == Value::Near) return {Value::Row, 0, a.number + (b.kind == Value::Number ? b.number : 0), 0};
    if (b.kind == Value::Near) return loaded(b, a);
    if (a.kind == Value::Number) return {Value::Row, 0, a.number, 0};
    if (b.kind == Value::Number) return {Value::Row, 0, b.number, 0};
    return {};
}
Value sum(const Unit& u, const Value& a, const Value& b) {
    const std::optional<uint32_t> x = number_of(u, a), y = number_of(u, b);
    if (x && y) return known(*x + *y);
    if (y) return a.kind == Value::Near ? Value{Value::Near, 0, a.number + *y, 0} : a.kind == Value::Entry ? Value{Value::Entry, a.step, a.number, a.base + *y} : Value{Value::Near, 0, *y, 0};
    if (x) return sum(u, b, a);
    if (a.kind == Value::Near && b.kind == Value::Unknown) return a;
    if (b.kind == Value::Near && a.kind == Value::Unknown) return b;
    return {};
}
// The word of a quadword that a rotation brings to the front. By an unknown number of bytes: which entry of a table it is.
Value rotated(const Value& a, const std::optional<uint32_t>& bytes) {
    if (a.kind == Value::Quad) return bytes ? turned(a.number, *bytes) : Value{Value::Entry, 4, a.number & kQuadMask, 0};
    if (a.kind == Value::Row) return bytes ? Value{Value::Entry, 16, a.number + (*bytes & 15), 0} : Value{Value::Entry, 4, a.number, 0};
    return {};
}
Value result(const Unit& u, uint32_t address, const Insn& n, const Values& v) {
    const Value &a = v[n.ra], &b = v[n.rb], &t = v[n.rt];
    const uint32_t i = uint32_t(n.imm);
    const std::optional<uint32_t> x = number_of(u, a), y = number_of(u, b);
    switch (n.op) {
        case Op::il: return known(i);
        case Op::ila: return known(i);
        case Op::ilh: return known(i << 16 | i);
        case Op::ilhu: return known(i << 16);
        case Op::iohl: if (const auto old = number_of(u, t)) return known(*old | i); break;
        case Op::a: return sum(u, a, b);
        case Op::ai: if (a.kind == Value::Unknown) break; return sum(u, a, known(i));             // the number is a distance then, and no address of a table
        case Op::sf: if (x) return sum(u, b, known(0u - *x)); break;
        case Op::sfi: if (x) return known(i - *x); break;
        case Op::ori: if (!i) return a; if (x) return known(*x | i); break;
        case Op::or_: if (n.ra == n.rb) return a; if (x && y) return known(*x | *y); break;
        case Op::and_: if (x && y) return known(*x & *y); break;
        case Op::andi: if (x) return known(*x & i); break;
        case Op::shli: if (x) return known((i & 63) < 32 ? *x << (i & 63) : 0); break;
        case Op::lqd: if (!x && a.kind != Value::Near) break; return loaded(x ? known(*x) : a, known(i));
        case Op::lqx: return loaded(x ? known(*x) : a, y ? known(*y) : b);
        case Op::lqa: return {Value::Quad, 0, i & kQuadMask, 0};
        case Op::lqr: return {Value::Quad, 0, isa::target(n, address) & kQuadMask, 0};
        case Op::rotqby: return rotated(a, y);
        case Op::rotqbyi: return rotated(a, i);
        case Op::rotqbybi: return rotated(a, y ? std::optional<uint32_t>(*y >> 3) : std::nullopt);
        case Op::brsl: case Op::brasl: return known(next(address));                 // of the kind that only asks for the program counter
        default: break;
    }
    return {};
}
}  // namespace

std::optional<uint32_t> number_of(const Unit& u, const Value& v) {
    if (v.kind == Value::Number) return v.number;
    if (v.kind != Value::Quad || v.number % 4) return std::nullopt;
    const uint32_t at = v.number & kCodeMask;
    return u.program.there[at / 4] ? std::optional<uint32_t>(u.program.word(at)) : std::nullopt;
}

void step(const Unit& u, uint32_t address, const Insn& n, Values& v) {
    if (isa::info(n.op).uses & isa::kWritesT) v[n.rt] = result(u, address, n, v);
}

Flows::Flows(const Unit& u, const std::set<uint32_t>& starts) : u_(u) {
    for (const uint32_t s : starts) begins_.set(s / 4);
    for (uint32_t w = 0; w < kWords; ++w) {
        if (!u.code[w]) continue;
        const uint32_t at = w * 4;
        const Insn n = u.insn(at);
        if (flow(u, n, at) == Flow::Next || flow(u, n, at) == Flow::ReadPlace) continue;
        begins_.set(next(at) / 4);
        each_way(u, at, n, [&](uint32_t to) { begins_.set(to / 4); });
    }
    std::vector<uint32_t> open;
    for (const uint32_t s : starts) if (u.code[s / 4]) join(s, {}, open);
    // Code that only a register leads to, or nothing that was found: something is unknown about all of it.
    const auto settle = [&] {
        while (!open.empty()) {
            const uint32_t block = open.back();
            open.pop_back();
            uint32_t last = block;
            const Values after = run(block, [&](uint32_t at, const Insn&, const Values&) { last = at; });
            leave(last, after, [&](uint32_t to, const Values& values) { join(to, values, open); });
        }
    };
    settle();
    for (uint32_t w = 0; w < kWords; ++w) if (u.code[w] && begins_[w] && !known_.contains(w * 4)) join(w * 4, {}, open), settle();
}

void Flows::join(uint32_t block, const Values& values, std::vector<uint32_t>& open) {
    const auto [at, fresh] = known_.try_emplace(block, values);
    bool changed = fresh;
    if (!fresh) for (size_t r = 0; r < values.size(); ++r) if (at->second[r].kind != Value::Unknown && at->second[r] != values[r]) at->second[r] = {}, changed = true;
    if (changed) open.push_back(block);
}

template <class Visit> Values Flows::run(uint32_t block, Visit visit) const {
    Values v = known_.at(block);
    for (uint32_t at = block; ; at = next(at)) {
        const Insn n = u_.insn(at);
        visit(at, n, v);
        const Flow f = flow(u_, n, at);
        if (f != Flow::Next && f != Flow::ReadPlace) return v;                      // what a branch does to the registers is said by leave()
        step(u_, at, n, v);
        const uint32_t w = next(at) / 4;
        if (!u_.code[w] || begins_[w]) return v;
    }
}

template <class Take> void Flows::leave(uint32_t last, const Values& after, Take take) const {
    const Insn n = u_.insn(last);
    Values v = after;
    if (is_call(flow(u_, n, last))) {                                               // the called function keeps its stack pointer and $80 to $127
        for (size_t r = 0; r < 80; ++r) if (r != 1) v[r] = {};
        v[n.rt] = {};
    }
    each_way(u_, last, n, [&](uint32_t to) { if (u_.code[to / 4]) take(to, v); });
}

void Flows::each(const std::function<void(uint32_t, const Insn&, const Values&)>& visit) const {
    for (uint32_t w = 0; w < kWords; ++w) if (known_.contains(w * 4)) run(w * 4, [&](uint32_t at, const Insn& n, const Values& v) { visit(at, n, v); });
}

}  // namespace nue::legacy::cell_spu::tool
