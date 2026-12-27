// States: where they begin, what calls and conditional branches do to them, and how two of them become one. What single instructions do is in step.cpp.
#include "analyse/machine.hpp"

#include <algorithm>

namespace nue::legacy::ppc::tool::analysis {

Value number(uint32_t n) {
    Value v;
    v.kind = Value::Number;
    v.add = n;
    return v;
}
bool same(const Value& a, const Value& b) {
    return a.kind == b.kind && a.add == b.add && a.shift == b.shift && a.symbol == b.symbol && a.bias == b.bias && a.table == b.table && a.stride == b.stride && a.width == b.width &&
           a.sign == b.sign;
}

Value Machine::unknown(uint64_t symbol, int32_t low, int32_t high) {
    Value v;
    v.kind = Value::Index;
    v.symbol = symbol;
    v.low = low;
    v.high = high;
    return v;
}
bool Machine::made_at(const Value& v, uint32_t address) { return v.named() && uint32_t(v.symbol >> 8) == address && (v.symbol >> 6 & 3) <= Old; }

// An instruction in a loop gives its number the same name each time. What other registers still hold of the time before gets another name, or it would pass for the
// new one.
void Machine::renew(State& s, uint32_t at) const {
    for (uint32_t n = 0; n < kValues; ++n) if (made_at(s.v[n], at)) s.v[n] = unknown(name(at, n, Old));
    for (Fact& f : s.cr) if (f.known && uint32_t(f.symbol >> 8) == at && (f.symbol >> 6 & 3) <= Old) f = {};
}
void Machine::define(State& s, const Insn& i, uint32_t reg, int32_t low, int32_t high) const {
    renew(s, i.address);
    s.v[reg] = unknown(name(i.address, reg, Defined), low, high);
}

State Machine::entry() const {
    State s;
    for (uint32_t n = 0; n < kValues; ++n) s.v[n] = unknown(name(function_, n, Entered));
    if (unit_.program.r2) s.v[2] = number(unit_.program.r2);
    if (unit_.program.r13) s.v[13] = number(unit_.program.r13);
    return s;
}
State Machine::anywhere(uint32_t address) const {
    State s = entry();
    for (uint32_t n = 0; n < kValues; ++n) if (s.v[n].kind != Value::Number) s.v[n] = unknown(name(address, n, Joined));
    return s;
}

bool Machine::of_stack(const Value& v, int32_t& offset) const {
    if (v.kind != Value::Index || v.shift != 0 || v.symbol != name(function_, 1, Entered)) return false;
    offset = int32_t(uint32_t(v.bias) + v.add);
    return true;
}
bool Machine::has_frame(const State& s) const {
    int32_t offset = 0;
    return !of_stack(s.v[1], offset) || offset != 0;
}

void Machine::call(State& s, const Insn& i) const {
    const bool direct = (i.op == Op::b || i.op == Op::bc) && !linked(i);
    const uint32_t to = direct ? unit_.branch_target(i) : 0;
    if (direct && to == i.address + 4) { s.v[kLink] = number(to); return; }         // no call: the code asks where it is
    renew(s, i.address);
    const auto lose = [&](uint32_t n) { s.v[n] = unknown(name(i.address, n, Defined)); };
    lose(0);
    for (uint32_t n = 3; n <= 12; ++n) lose(n);
    if (restores_.contains(to)) for (uint32_t n = 14; n < 32; ++n) lose(n);
    lose(kCtr);
    lose(kLink);
    s.cr.fill({});
}

void Machine::refine(State& s, const Insn& i, bool taken) const {
    const uint32_t bo = i.rd(), bi = i.ra();
    if ((bo & 0x10) || (!taken && !(bo & 4))) return;                               // it looks at CTR alone, or CTR may be why it did not go
    const Fact f = s.cr[bi >> 2];
    if (!f.known) return;
    const bool set = taken == bool(bo & 8);                                         // the bit of the condition register, on this way
    int64_t low = kLowest, high = kHighest;
    bool below_zero = f.sign;                                                       // a negative number may be on this way too: as an unsigned one it is large
    switch (bi & 3) {
        case 0:
            if (set) high = int64_t(f.limit) - 1;
            else { low = f.limit; below_zero = true; }
            break;
        case 1:
            if (set) { low = int64_t(f.limit) + 1; below_zero = true; }
            else high = f.limit;
            break;
        case 2:
            if (!set) return;
            low = high = f.limit;
            break;
        default: return;
    }
    if (!below_zero) low = std::max<int64_t>(low, 0);
    for (Value& v : s.v) {
        if (!v.named() || v.symbol != f.symbol) continue;
        const int64_t by = int32_t(uint32_t(v.bias) - uint32_t(f.bias));            // v is this much more than what was compared
        if (by != 0 && (low == kLowest || high == kHighest || low + by < kLowest || high + by > kHighest)) continue;        // it may have gone past the largest number
        if (!f.sign && below_zero && v.low < 0) continue;
        const int64_t least = std::max<int64_t>(v.low, low + by), most = std::min<int64_t>(v.high, high + by);
        if (least > most) continue;                                                 // a way that nobody goes
        v.low = int32_t(least);
        v.high = int32_t(most);
        if (high != kHighest) v.checked = true;
    }
}

namespace {
bool join_value(Value& a, const Value& b, uint64_t joined, bool widen, const Value& unknown) {
    if (same(a, b)) {
        const int32_t low = std::min(a.low, b.low), high = std::max(a.high, b.high);
        const bool checked = a.checked && b.checked, presumed = a.presumed || b.presumed;
        if (low == a.low && high == a.high && checked == a.checked && presumed == a.presumed) return false;
        a.low = low == a.low || !widen ? low : kLowest;
        a.high = high == a.high || !widen ? high : kHighest;
        a.checked = checked && a.high != kHighest;
        a.presumed = presumed;
        return true;
    }
    if (a.kind == Value::Index && a.symbol == joined && a.bias == 0 && a.shift == 0 && a.add == 0) return false;    // different numbers met here before
    a = unknown;
    return true;
}
}  // namespace

bool Machine::join(State& into, const State& from, uint32_t block, bool widen) const {
    bool changed = false;
    for (uint32_t n = 0; n < kValues; ++n) {
        const uint64_t joined = name(block, n, Joined);
        if (join_value(into.v[n], from.v[n], joined, widen, unknown(joined))) changed = true;
    }
    for (size_t n = 0; n < into.cr.size(); ++n)
        if (into.cr[n].known && !(into.cr[n] == from.cr[n])) { into.cr[n] = {}; changed = true; }
    if (std::erase_if(into.slots, [&](const Slot& o) { return std::none_of(from.slots.begin(), from.slots.end(), [&](const Slot& f) { return f == o; }); }) != 0) changed = true;
    return changed;
}

}  // namespace nue::legacy::ppc::tool::analysis
