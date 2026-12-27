// Forward propagation over a whole function, with calls that destroy r0 to r7: after saturn-recomp and saturnkit (recomp/discover.py, `_constants` and `_transfer`), where it finds the addresses that Hitachi's
// compiler keeps in r8 to r14. Values that are not numbers, limits and what is on the stack are NUE's. Notice in ../licenses/, commits in README.md.
#include "analyse/constants.hpp"

#include <algorithm>
#include <cstddef>

namespace nue::legacy::sh::recomp::discovery {

static constexpr unsigned kStale = 64, kGiven = 32;              // `which` of a symbol: 0 to 17 the register it was made for
static constexpr size_t kMostChoices = 8, kMostLimits = 16;

uint32_t Constants::intern(uint32_t place, unsigned which) {
    const auto [at, fresh] = ids_.try_emplace(uint64_t(place) << 8 | which, uint32_t(symbols_.size()));
    if (fresh) symbols_.emplace_back();
    return at->second;
}

Value Constants::define(State& s, uint32_t place, unsigned which, Symbol what) {
    const uint32_t id = intern(place, which);
    for (unsigned k = 0; k < State::kRegisters; ++k) if (s.r[k].symbol == id) s.r[k] = {intern(place, kStale + k), 1, 0};
    std::erase_if(s.memory, [&](const State::Word& w) { return w.address.symbol == id || w.value.symbol == id; });
    std::erase_if(s.limits, [&](const State::Limit& l) { return l.symbol == id; });
    if (s.t.n.symbol == id || s.t.m.symbol == id) s.t = {};
    symbols_[id] = std::move(what);
    return {id, 1, 0};
}

State Constants::stranger(uint32_t a) {
    State s;
    for (unsigned k = 0; k < State::kRegisters; ++k) s.r[k] = {intern(a | 1, kGiven + k), 1, 0};
    return s;
}

// Two ways meet at `a` with different values in a register. When both are numbers it is one of them; otherwise it is a new unknown, the same one every time.
bool Constants::join(Value& x, Value y, uint32_t a, unsigned which) {
    if (x == y) return false;
    const uint32_t id = intern(a | 1, which);
    const Value mine{id, 1, 0};
    if (x == mine && symbols_[id].kind == Symbol::opaque) return false;
    std::vector<uint32_t> numbers;
    bool all = true;
    for (const Value& v : {x, y}) {
        if (v.known()) numbers.push_back(v.offset);
        else if (v.scale == 1 && v.offset == 0 && symbols_[v.symbol].kind == Symbol::choice) numbers.insert(numbers.end(), symbols_[v.symbol].numbers.begin(), symbols_[v.symbol].numbers.end());
        else all = false;
    }
    std::vector<uint32_t> once;
    for (uint32_t n : numbers) if (std::find(once.begin(), once.end(), n) == once.end()) once.push_back(n);
    Symbol& p = symbols_[id];
    if (all && once.size() <= kMostChoices) {
        const bool same = x == mine && p.numbers.size() == once.size();
        p.kind = Symbol::choice;
        p.numbers = std::move(once);
        x = mine;
        return !same;
    }
    p = Symbol{};
    x = mine;
    return true;
}

void Constants::meet(uint32_t a, const State& s) {
    const auto [at, fresh] = at_.try_emplace(a, s);
    if (fresh) { waiting_.insert(a); return; }
    State& old = at->second;
    bool changed = false;
    for (unsigned k = 0; k < State::kRegisters; ++k) changed |= join(old.r[k], s.r[k], a, k);
    changed |= std::erase_if(old.memory, [&](const State::Word& w) { return std::find(s.memory.begin(), s.memory.end(), w) == s.memory.end(); }) != 0;
    if (old.t.kind != State::Compare::none && !(old.t == s.t)) { old.t = {}; changed = true; }
    for (size_t n = 0; n < old.limits.size();) {
        State::Limit& l = old.limits[n];
        const auto same = std::find_if(s.limits.begin(), s.limits.end(), [&](const State::Limit& o) { return o.symbol == l.symbol && o.scale == l.scale && o.offset == l.offset; });
        if (same == s.limits.end()) { old.limits.erase(old.limits.begin() + ptrdiff_t(n)); changed = true; continue; }
        if (same->most > l.most) { l.most = same->most; changed = true; }
        ++n;
    }
    if (changed) waiting_.insert(a);
}

void Constants::go_on(uint32_t to, const State& s, Observer* observer) {
    if (!observer) { if (walk_.starts.count(to)) meet(to, s); return; }
    if (walk_.tails.count(to)) observer->leaves(to, s);
    if (const Instruction& i = map_.at(to); walk_.starts.count(to) && (i.op == Op::jmp || i.op == Op::braf)) observer->arrives(s, i);
}

void Constants::called(State& s, uint32_t a) {
    for (unsigned k = 0; k < 8; ++k) s.r[k] = unknown(s, a, k);
    s.r[State::kMacl] = unknown(s, a, State::kMacl);
    s.t = {};
    const uint32_t stack = s.r[15].symbol;                       // what is on it stays; everything else may have been written
    std::erase_if(s.memory, [&](const State::Word& w) { return w.address.symbol != stack; });
}

static void limit(State& s, Value v, uint32_t most) {
    if (v.known()) return;
    for (State::Limit& l : s.limits) if (l.symbol == v.symbol && l.scale == v.scale && l.offset == v.offset) { l.most = std::min(l.most, most); return; }
    if (s.limits.size() >= kMostLimits) s.limits.pop_back();
    s.limits.insert(s.limits.begin(), State::Limit{v.symbol, v.scale, v.offset, most});                // the last comparison is the first that is asked
}

// What a comparison says on the side where T is `set`. A signed one counts as unsigned: an index below 0 is excluded by the program somewhere else, or is not one.
static void compared(State& s, const State::Compare& t, bool set) {
    using C = State::Compare;
    if (t.kind == C::none) return;
    const bool is_signed = t.kind == C::ge || t.kind == C::gt, or_equal = t.kind == C::hs || t.kind == C::ge;
    const Value& bound = set ? t.n : t.m;                        // set: m <= n, or m < n. Clear: n < m, or n <= m
    const Value& index = set ? t.m : t.n;
    if (!bound.known() || (is_signed && int32_t(bound.offset) < 0)) return;
    const bool reaches = set ? or_equal : !or_equal;             // the bound itself is allowed
    if (reaches) limit(s, index, bound.offset);
    else if (bound.offset) limit(s, index, bound.offset - 1);
}

void Constants::line(uint32_t a, State s, Observer* observer) {
    for (;;) {
        const Instruction& i = map_.at(a);
        if (observer) observer->instruction(s, i, nullptr);
        const State::Compare t = s.t;                            // a jump reads T, and its register, before the slot runs
        const Value to = s.r[i.m & 15];
        if (i.is(isa::kDelayed)) {
            const Instruction& slot = map_.at(a + 2);
            if (observer) observer->instruction(s, slot, &i);
            step(s, slot, &i);
        }
        if (i.is(isa::kConditional)) {
            const bool when = i.op == Op::bt || i.op == Op::bt_s;
            State taken = s;
            compared(taken, t, when);
            go_on(i.target(), taken, observer);
            compared(s, t, !when);
        } else if (i.is(isa::kCall)) {
            called(s, a);
        } else if (i.is(isa::kReturn)) {
            return;
        } else if (i.is(isa::kIndirect)) {
            const auto table = walk_.tables.find(a);
            if (table != walk_.tables.end()) for (uint32_t target : table->second.targets) go_on(target, s, observer);
            else if (to.known()) go_on(map_.fold(i.op == Op::braf ? to.offset + a + 4 : to.offset), s, observer);
            return;
        } else if (i.is(isa::kBranch)) {
            go_on(i.target(), s, observer);
            return;
        } else {
            step(s, i, nullptr);
        }
        a += length(i);
        const auto how = walk_.reached.find(a);
        if (!walk_.starts.count(a) || (how != walk_.reached.end() && (how->second & (kJumped | kEntered))) || fallen_into_.count(a)) { go_on(a, s, observer); return; }
    }
}

void Constants::run() {
    symbols_.assign(2, Symbol{});
    ids_.clear();
    at_.clear();
    waiting_.clear();
    fallen_into_.clear();
    blocks_of(map_, walk_, &fallen_into_);
    if (!walk_.starts.count(walk_.address)) return;
    State entry = stranger(walk_.address);
    for (unsigned k = 0; k < 7; ++k) if (walk_.kept.known >> k & 1) entry.r[8 + k] = number(walk_.kept.value[k]);
    meet(walk_.address, entry);
    // It ends by itself: a register changes from one value to one of a few and then to the unknown of that place. The limit is for what nobody thought of; what is left out then is only not known.
    size_t left = 64 * (walk_.reached.size() + 16);
    auto next = walk_.reached.begin();
    while (left) {
        if (waiting_.empty()) {
            // Lines that no jump is known to lead to: what an open jump, or somebody who said how long the function is, brought in.
            while (next != walk_.reached.end() && (!walk_.starts.count(next->first) || !(next->second & (kJumped | kEntered)) || at_.count(next->first))) ++next;
            if (next == walk_.reached.end()) break;
            meet(next->first, stranger(next->first));
            continue;
        }
        const uint32_t a = *waiting_.begin();                    // in the order of addresses: heads of loops settle first
        waiting_.erase(waiting_.begin());
        line(a, at_.at(a), nullptr);
        --left;
    }
}

void Constants::observe(Observer& observer) {
    for (const auto& [a, s] : at_) line(a, s, &observer);
}

}  // namespace nue::legacy::sh::recomp::discovery
