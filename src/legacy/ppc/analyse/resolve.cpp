// Every bctr of a function: where it goes decides what else belongs to the function, and what belongs to it may change what is known at the bctr. So the two take
// turns until nothing changes.
#include "analyse/explore.hpp"
#include "analyse/flow.hpp"
#include "analyse/shapes.hpp"

#include <algorithm>
#include <utility>

#include <fmt/format.h>

namespace nue::legacy::ppc::tool::analysis {
namespace {
constexpr int kRounds = 256, kChanges = 4;              // a switch reached through a case of a switch, and so on; how often an answer may change before it is none
}  // namespace

void Explorer::resolve(Body& b) {
    std::map<uint32_t, int> changes;
    for (int round = 0; round < kRounds; ++round) {
        const uint32_t end = end_of(b.start);
        for (auto j = b.jumps.lower_bound(end); j != b.jumps.end(); j = b.jumps.erase(j))
            if (const uint32_t owner = start_of(j->first); owner != b.start) moved_[owner].insert(*j);
        if (b.jumps.empty()) return;

        const std::vector<uint32_t>& roots = starts.at(b.start).roots;
        const Machine machine(unit, b.start, restores);
        Flow flow(unit, code, machine, tables, b.start, end);
        std::map<uint32_t, Jump> now;
        if (flow.run(roots))
            flow.each([&](const Insn& i, const State& s) {
                if (i.op == Op::bcctr && b.jumps.contains(i.address)) now[i.address] = read_jump({unit, code, machine, i.address, b.start, end}, s);
            });
        bool changed = false;
        for (auto& [at, jump] : b.jumps) {
            // A loop comes back to a switch with other registers: an answer has to hold with them as well. Not with those of code that nothing leads to.
            if ((!roots.empty() && jump.what != Jump::Unknown) || b.closed.contains(at)) continue;
            const auto found = now.find(at);
            Jump next = found == now.end() ? Jump{} : found->second;
            if (same(next, jump)) continue;
            if (++changes[at] > kChanges || (jump.what == Jump::Switch && next.what != Jump::Switch)) {
                b.closed.insert(at);
                next = {};
            }
            jump = std::move(next);
            changed = true;
            take(b, at, jump);
        }
        if (!changed) return;
        walk(b);
    }
}

void Explorer::take(Body& b, uint32_t at, const Jump& found) {
    if (found.what != Jump::Switch) {
        tables.erase(at);
        if (found.what == Jump::Leaves) for (const uint32_t f : found.functions) add(f);
        return;
    }
    tables[at] = found.table;
    if (found.bytes) places[found.place] = std::max(places[found.place], found.bytes);
    for (uint32_t cell = found.place & ~3u; cell < found.place + found.bytes; cell += 4) if (!code.is(cell, kReached)) code.mark(cell, kTable);
    for (const uint32_t label : found.table.labels) {
        labels.insert(label);
        if (unit.external(label)) continue;
        code.mark(label, kBlock);
        if (label - b.start < end_of(b.start) - b.start) b.stack.push_back(label);
        else add(label);
    }
}

// A function without a frame may end in a jump through a pointer, and may as well have a switch whose table nobody could find. When code follows the bctr that nothing leads to,
// and then more of the same function, it was the switch: these are its cases.
void Explorer::look_behind(Body& b) {
    const uint32_t end = end_of(b.start);
    for (auto& [at, jump] : b.jumps) {
        if (jump.what != Jump::Leaves || !jump.functions.empty() || !ends(code.at(at))) continue;
        if (code.op(at + 4) == Op::bclr || code.word(at + 4) == kNop) continue; // a return that the compiler left there, padding
        uint32_t to = at + 4;
        while (to < end && code.op(to) != Op::invalid && !code.is(to, kReached | kTable)) to += 4;
        if (to == at + 4 || (to < end ? !code.is(to, kReached) : b.size == 0)) continue;
        b.closed.insert(at);
        jump = {};
    }
}

void Explorer::finish(const Body& b) {
    for (const auto& [at, jump] : b.jumps) {
        if (jump.what != Jump::Unknown || !lost.insert(at).second) continue;
        const uint32_t start = start_of(at);
        if (!unit.options.flat_functions.contains(start)) notes.push_back(fmt::format("{:08X}: a bctr without a table that can be read: the function {:08X} is flat", at, start));
        if (!starts.at(start).size && absorbed_.insert(start).second) absorbing_.push_back(start);
    }
}

bool Explorer::revisit() {
    if (moved_.empty()) return false;
    const auto first = moved_.begin();
    Body b = body(first->first);
    b.jumps = std::move(first->second);
    moved_.erase(first);
    resolve(b);
    finish(b);
    return true;
}

bool Explorer::take_later() {
    while (!later_.empty()) {
        const uint32_t to = *later_.begin();
        later_.erase(later_.begin());
        if (code.is(to, kReached | kTable | kStart)) continue;                  // of a function that was found since: extents.cpp asks whether it can be divided there
        add(to);
        return true;
    }
    return false;
}

// The cases of a switch that nobody can read follow its bctr. Without them the function would end there, and jump into nothing: so what follows is taken for part of it,
// up to the next function that is known or shows how functions begin.
bool Explorer::absorb() {
    if (absorbing_.empty()) return false;
    const uint32_t start = absorbing_.back();
    absorbing_.pop_back();
    const auto first = lost.lower_bound(start);
    if (first == lost.end()) return true;
    Body b = body(start);
    for (uint32_t at = *first + 4; code.has(at) && !code.is(at, kStart); at += 4) {
        if (code.is(at, kReached | kTable)) continue;
        if (code.op(at) == Op::invalid || prologue(code, at)) break;
        root(b, at);
    }
    resolve(b);
    finish(b);
    return true;
}

}  // namespace nue::legacy::ppc::tool::analysis
