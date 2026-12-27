#include "analyse/explore.hpp"

#include "analyse/shapes.hpp"

#include <algorithm>
#include <iterator>
#include <unordered_map>

namespace nue::legacy::ppc::tool::analysis {

Explorer::Explorer(Unit& u) : unit(u), code(u) {
    if (u.options.flat_functions.empty()) return;
    std::unordered_map<uint32_t, uint32_t> sizes(u.options.functions.begin(), u.options.functions.end());
    for (const FunctionSeed& f : u.program.functions) if (f.size) sizes.try_emplace(f.address, f.size);
    for (const uint32_t address : u.options.flat_functions)
        if (const auto known = sizes.find(address); known != sizes.end() && known->second >= 4) whole_[address] = known->second & ~3u;
}

uint32_t Explorer::whole(uint32_t address) const {
    const auto after = whole_.upper_bound(address);
    if (after == whole_.begin()) return 0;
    const auto& [start, size] = *std::prev(after);
    return address - start < size ? start : 0;
}
bool Explorer::in_table(uint32_t address) const {
    const auto after = places.upper_bound(address);
    return after != places.begin() && address - std::prev(after)->first < std::prev(after)->second;
}
uint32_t Explorer::start_of(uint32_t address) const { return std::prev(starts.upper_bound(address))->first; }
uint32_t Explorer::end_of(uint32_t start) const {
    const Code::Part* part = code.part(start);
    if (!part) return start;
    const auto s = starts.find(start);
    uint32_t end = part->end;
    if (s != starts.end() && s->second.size && s->second.size < end - start) end = start + s->second.size;
    const auto next = starts.upper_bound(start);
    return next == starts.end() ? end : std::min(end, next->first);
}

void Explorer::add(uint32_t address, uint32_t size) {
    size &= ~3u;
    if ((!size && code.is(address, kStart)) || !code.has(address) || unit.external(address)) return;
    if (const uint32_t w = whole(address); w != 0 && w != address) { entries[w].insert(address); return; }
    const auto [s, first] = starts.try_emplace(address);
    if (size && !s->second.size) s->second.size = size;
    if (!first) return;
    if (!size && s != starts.begin()) {                                         // the middle of a function whose size is known: the rest of it
        const auto& [before, theirs] = *std::prev(s);
        if (address - before < theirs.size) s->second.size = theirs.size - (address - before);
    }
    code.mark(address, kStart);
    waiting_.push_back(address);
}
void Explorer::add_outside(uint32_t address, uint32_t size) {
    if (!code.has(address)) return;
    Start& s = starts[address];
    s.outside = true;
    if (size) s.size = size & ~3u;
    code.mark(address, kStart);
}

void Explorer::run() {
    for (;;) {
        if (!waiting_.empty()) {
            const uint32_t start = waiting_.back();
            waiting_.pop_back();
            follow(start);
        } else if (!revisit() && !take_later() && !absorb()) return;
    }
}

Explorer::Body Explorer::body(uint32_t start) const {
    Body b;
    b.start = start;
    b.size = starts.at(start).size;
    b.whole = whole_.contains(start);
    return b;
}

void Explorer::follow(uint32_t start) {
    if (starts.at(start).outside) return;
    Body b = body(start);
    walk(b, start);
    resolve(b);
    look_behind(b);
    if (b.size) {
        // Whoever gave the size says that all of it is code: also what comes after a jump that nobody can follow. What is no instruction is no code.
        const uint32_t end = end_of(start);
        const size_t before = starts.at(start).roots.size();
        for (uint32_t at = start; at < end && (at == start || !code.is(at, kStart)); at += 4)
            if (!code.is(at, kReached | kTable) && code.op(at) != Op::invalid) root(b, at);
        if (starts.at(start).roots.size() != before) resolve(b);
    }
    finish(b);
}

void Explorer::root(Body& b, uint32_t at) {
    starts.at(b.start).roots.push_back(at);
    code.mark(at, kBlock);
    walk(b, at);
}

void Explorer::walk(Body& b, uint32_t from) {
    b.stack.push_back(from);
    walk(b);
}
void Explorer::walk(Body& b) {
    while (!b.stack.empty()) {
        uint32_t at = b.stack.back();
        b.stack.pop_back();
        for (;; at += 4) {
            if (!code.has(at) || code.is(at, kReached | kTable) || (at != b.start && code.is(at, kStart)) || (b.size && at - b.start >= b.size)) break;
            const Insn i = code.at(at);
            if (i.op == Op::invalid) break;
            code.mark(at, kReached);
            constant(b, i);
            if (!step(b, i)) break;
        }
    }
}

bool Explorer::step(Body& b, const Insn& i) {
    const uint32_t at = i.address, next = at + 4;
    switch (i.op) {
        case Op::b: case Op::bc: {
            const bool known = !unit.linked.contains(at);
            const uint32_t to = known ? unit.branch_target(i) : 0;
            if (i.link()) {
                if (known && to == next) return true;                           // it only reads the program counter
                if (known) call(b, to);
                return returns(b.size, next);
            }
            if (known) jump(b, at, to, ends(i));
            return !ends(i);
        }
        case Op::bclr: return i.link() ? returns(b.size, next) : !ends(i);
        case Op::bcctr:
            if (i.link()) return returns(b.size, next);
            if (const auto given = unit.options.jump_tables.find(at); given != unit.options.jump_tables.end()) {
                tables[at] = given->second;
                for (const uint32_t to : given->second.labels) { labels.insert(to); jump(b, at, to, false); }
            } else if (i.rd() & 4) b.jumps.try_emplace(at);                     // the form that counts CTR is invalid: the translator says so
            return !ends(i);
        case Op::rfi: case Op::rfid: return false;
        case Op::tw: case Op::twi: case Op::td: case Op::tdi: return i.rd() != 31 || returns(b.size, next);
        default: return true;
    }
}

// Behind a call that never comes back (abort, a jump to the system) the compiler puts nothing, and the next function follows. LR is gone after a call, so code that
// saves it there belongs to somebody else.
bool Explorer::returns(uint32_t size, uint32_t next) {
    if (size || !prologue(code, next) || code.is(next, kReached)) return true;
    later_.insert(next);
    return false;
}

void Explorer::call(Body& b, uint32_t to) {
    if (!code.has(to) || unit.external(to)) return;
    if (b.whole && to - b.start < b.size) { code.mark(to, kBlock); b.stack.push_back(to); }
    else add(to);
}

void Explorer::jump(Body& b, uint32_t at, uint32_t to, bool always) {
    if (!code.has(to) || unit.external(to)) return;
    code.mark(to, kBlock);
    if (stays(b, at, to, always)) b.stack.push_back(to);
    else leave(to);
}

bool Explorer::stays(const Body& b, uint32_t at, uint32_t to, bool always) const {
    if (to == b.start) return true;
    if (to < b.start || (b.size && to - b.start >= b.size) || code.part(to) != code.part(b.start)) return false;
    if (b.whole) return true;
    if (code.is(to, kStart | kCalled)) return false;
    if (const auto next = starts.upper_bound(b.start); next != starts.end() && next->first <= to) return false;
    if (b.size || code.is(to, kReached)) return true;
    if (code.word(to - 4) == 0) return false;                                   // padding, which is between functions
    return !always || !(prologue(code, to) || leaves_frame(code, at));
}

void Explorer::leave(uint32_t to) {
    if (code.is(to, kStart) || code.op(to) == Op::invalid) return;
    if (code.is(to, kCalled)) add(to);
    else later_.insert(to);
}

// lis and addi, or ori: an address of code may be a function that somebody is told of. Read in the order the code is followed; it need not be exact, because what comes
// of it is looked at before it counts.
void Explorer::constant(Body& b, const Insn& i) {
    if (i.op != Op::addis && i.op != Op::addi && i.op != Op::ori) return;
    const uint32_t d = i.rd(), a = i.ra(), from = i.op == Op::ori ? d : a;
    if (i.op == Op::addis) {
        b.highs &= ~(1u << d);
        if (a != 0 || unit.linked.contains(i.address)) return;
        b.high[d] = i.uimm() << 16;
        b.highs |= 1u << d;
        return;
    }
    if ((i.op == Op::addi && a == 0) || !(b.highs >> from & 1) || unit.linked.contains(i.address)) return;
    const uint32_t address = i.op == Op::addi ? b.high[from] + uint32_t(i.simm()) : b.high[from] | i.uimm();
    if (code.has(address)) made.push_back(address);
}

}  // namespace nue::legacy::ppc::tool::analysis
