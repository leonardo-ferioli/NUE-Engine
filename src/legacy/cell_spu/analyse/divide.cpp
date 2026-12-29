// Every instruction belongs to one function. What several functions lead to, such as an end they share, goes to the one it lies behind; the others jump there. Without that rule a
// loop that many functions go back to would be in each of them.
#include "analyse/analysis.hpp"
#include "analyse/flow.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::cell_spu::tool {
namespace {
// Of two functions that lead to `address`: the nearest one before it, or else the lowest.
uint32_t better(uint32_t address, uint32_t a, uint32_t b) {
    if (a == Unit::kNobody) return b;
    if ((a <= address) != (b <= address)) return a <= address ? a : b;
    return a <= address ? std::max(a, b) : std::min(a, b);
}

void assign(Unit& u, const std::set<uint32_t>& starts) {
    u.owner.assign(kWords, Unit::kNobody);
    std::vector<uint32_t> seen(kWords, Unit::kNobody), open;                        // the last start that came by
    for (const uint32_t start : starts) {
        open.assign(1, start);
        while (!open.empty()) {
            const uint32_t at = open.back();
            open.pop_back();
            if (!u.code[at / 4] || seen[at / 4] == start || (at != start && starts.contains(at))) continue;
            seen[at / 4] = start;
            u.owner[at / 4] = better(at, u.owner[at / 4], start);
            each_way(u, at, u.insn(at), [&](uint32_t to) { open.push_back(to); });
        }
    }
}
std::string name_of(const Unit& u, uint32_t start) {
    char digits[16];
    std::snprintf(digits, sizeof digits, "_%05X", unsigned(start));
    return u.program.name + digits;
}
}  // namespace

void divide(Unit& u, std::set<uint32_t> starts, const std::set<uint32_t>& loose) {
    std::erase_if(starts, [&](uint32_t start) { return !u.program.holds(start) || !u.code[start / 4]; });
    assign(u, starts);
    bool more = false;
    for (const uint32_t place : loose) if (u.program.holds(place) && u.owner[place / 4] == Unit::kNobody) starts.insert(place), more = true;
    if (more) assign(u, starts);
    // What was tried, and then used for nothing.
    for (uint32_t w = 0; w < kWords; ++w) if (u.owner[w] == Unit::kNobody) u.code.reset(w);
    u.functions.clear();
    for (const uint32_t start : starts) u.functions[start] = {start, name_of(u, start), {}, {}, 0};
    for (uint32_t w = 0; w < kWords; ++w) if (u.code[w]) u.functions.at(u.owner[w]).code.push_back(w * 4);
}

void find_entries(Unit& u, const std::set<uint32_t>& made) {
    const auto enter = [&](uint32_t place) {
        if (!u.program.holds(place) || !u.code[place / 4]) return;
        const uint32_t owner = u.owner[place / 4];
        if (owner != place) u.functions.at(owner).entries.insert(place);
    };
    for (const uint32_t place : made) enter(place);
    for (uint32_t w = 0; w < kWords; ++w) {
        if (!u.code[w]) continue;
        const uint32_t at = w * 4;
        const isa::Insn n = u.insn(at);
        const Flow f = flow(u, n, at);
        // The host is asked, and control may leave: calls, channels, a stop, a change of the code.
        if (is_call(f) || f == Flow::Stop || n.op == isa::Op::rdch || n.op == isa::Op::wrch || n.op == isa::Op::sync) enter(next(at));
        if (f == Flow::Stay) enter(at);
        const bool enables = through_register(f) && n.enables() && !n.disables();
        each_way(u, at, n, [&](uint32_t to) {
            const bool other = u.code[to / 4] && u.owner[to / 4] != u.owner[w];
            const bool looks_up = enables || (to <= at && u.options.loop_checks);           // recomp/ways.cpp: a program that was interrupted goes on there
            if (other || looks_up || through_register(f)) enter(to);
        });
    }
}

void find_extent(Unit& u) {
    u.begin = kLocalStore, u.end = 0;
    for (uint32_t w = 0; w < kWords; ++w) if (u.code[w]) u.begin = std::min(u.begin, w * 4), u.end = w * 4 + 4;
    if (u.begin >= u.end) { u.begin = u.end = 0; return; }
    if (!u.options.relocatable) return;
    // Programs are loaded to a quadword, and that is where run() looks for them.
    while (u.begin % 16 && u.program.holds(u.begin - 4)) u.begin -= 4;
    if (u.begin % 16) u.problems.push_back("a relocatable program has to begin at a quadword");
}

}  // namespace nue::legacy::cell_spu::tool
