// What the configuration says about functions, laid over what the analysis found, and what the branches of the program ask of it. After this every place that a
// direct branch goes to is the start of a function, an entry of a flat one, or a problem.
#include "recomp/unit.hpp"

#include <algorithm>

#include <fmt/format.h>

namespace nue::legacy::ppc::tool {
namespace {

Function* around(Unit& u, uint32_t address) { return const_cast<Function*>(u.function_around(address)); }

// A function of its own from this address on. One that is there already is cut in two: its first part runs on into the second.
void start_function(Unit& u, uint32_t address) {
    if (u.functions.contains(address) || u.external(address) || !u.executable(address)) return;
    Function f;
    f.address = address;
    f.name = fmt::format("{}_{:08X}", u.program.name, address);
    if (Function* whole = around(u, address)) {
        if (whole->flat) { whole->entries.insert(address); return; }
        f.size = whole->address + whole->size - address;
        whole->size = address - whole->address;
    } else {
        const Section& s = *u.program.find(address);
        uint32_t end = s.address + uint32_t(s.bytes.size() & ~size_t(3));
        if (const auto next = u.functions.upper_bound(address); next != u.functions.end()) end = std::min(end, next->first);
        f.size = end - address;
    }
    u.functions.emplace(address, std::move(f));
}

// The compilers' helpers that save and restore registers: one instruction per register, called at the first one that is needed.
void start_helpers(Unit& u) {
    const Options& o = u.options;
    const struct { uint32_t address, labels, step; } helpers[] = {
        {o.savegpr_14, 18, 4}, {o.restgpr_14, 18, 4}, {o.savefpr_14, 18, 4}, {o.restfpr_14, 18, 4}, {o.savevr_20, 12, 8}, {o.restvr_20, 12, 8}};
    for (const auto& h : helpers)
        if (h.address) for (uint32_t k = 0; k < h.labels; ++k) start_function(u, h.address + k * h.step);
}

// Flat functions whose size somebody gives: what the analysis took for functions inside them are places where they are entered.
void widen_flat(Unit& u) {
    std::vector<uint32_t> flat;
    for (const uint32_t address : u.options.flat_functions) {
        start_function(u, address);
        const auto f = u.functions.find(address);
        if (f == u.functions.end()) { u.problem(fmt::format("{:08X}: flat_functions names it, and there is no code", address)); continue; }
        f->second.flat = true;
    }
    for (const auto& [address, f] : u.functions) if (f.flat) flat.push_back(address);
    if (flat.empty()) return;
    std::map<uint32_t, uint32_t> sizes = u.options.functions;
    for (const FunctionSeed& s : u.program.functions) if (s.size) sizes.emplace(s.address, s.size);
    for (const uint32_t address : flat) {
        const auto known = sizes.find(address);
        const auto self = u.functions.find(address);
        if (known == sizes.end() || self == u.functions.end() || known->second <= self->second.size) continue;      // taken in by another one, or whole already
        const Section& s = *u.program.find(address);
        const uint32_t end = std::min(address + (known->second & ~3u), s.address + uint32_t(s.bytes.size() & ~size_t(3)));
        Function& f = self->second;
        uint32_t reaches = end;
        for (auto inner = std::next(self); inner != u.functions.end() && inner->first < end; inner = u.functions.erase(inner)) {
            f.entries.insert(inner->first);
            f.entries.insert(inner->second.entries.begin(), inner->second.entries.end());
            reaches = std::max(reaches, inner->first + inner->second.size);
        }
        f.size = end - address;
        f.entries.erase(f.entries.lower_bound(end), f.entries.end());
        if (reaches > end) start_function(u, end);
    }
}

void take_entries(Unit& u) {
    for (const auto& [address, entries] : u.options.entries) {
        const auto f = u.functions.find(address);
        for (const uint32_t entry : entries) {
            if (f == u.functions.end() || entry - address >= f->second.size || (entry & 3)) { u.problem(fmt::format("{:08X}: an entry at {:08X}, which is not inside the function", address, entry)); continue; }
            f->second.flat = true;
            if (entry != address) f->second.entries.insert(entry);
        }
    }
}

// Calls f(function, address of the branch, target, whether it is a call) for every direct branch of the program.
template <class F> void each_branch(Unit& u, F f) {
    for (auto& [address, function] : u.functions)
        for (uint32_t at = address; at < address + function.size; at += 4) {
            uint32_t w = 0;
            if (!u.word(at, w)) break;
            const uint32_t primary = w >> 26;
            if ((primary != 18 && primary != 16) || u.linked.contains(at)) continue;
            const Insn i{w, at, primary == 18 ? Op::b : Op::bc};
            f(function, at, u.branch_target(i), i.link());
        }
}

// A branch from outside into the middle of a function, or a call from inside: that function has to be a flat one, which can be entered there.
void enter_middles(Unit& u) {
    each_branch(u, [&](Function& from, uint32_t at, uint32_t to, bool link) {
        const bool own = to - from.address < from.size;
        if ((own && (!link || to == at + 4)) || u.functions.contains(to) || u.external(to)) return;
        Function* f = around(u, to);
        if (!f || (to & 3)) return;                                                 // a problem, when the branch is translated
        f->flat = true;
        if (!own) f->entries.insert(to);
    });
}

void find_returning_twice(Unit& u) {
    u.returning_twice = u.options.save_context;
    if (u.returning_twice.empty()) return;
    for (bool more = true; more;) {                                                 // `b setjmp` and nothing else, under another name
        more = false;
        for (const auto& [address, f] : u.functions) {
            const Insn i = u.insn(address);
            if (i.op == Op::b && !i.link() && u.returning_twice.contains(u.branch_target(i)) && u.returning_twice.insert(address).second) more = true;
        }
    }
    each_branch(u, [&](Function& from, uint32_t, uint32_t to, bool link) { if (link && u.returning_twice.contains(to)) from.saves = true; });
}

}  // namespace

void settle_functions(Unit& u) {
    start_helpers(u);
    widen_flat(u);
    take_entries(u);
    enter_middles(u);
    find_returning_twice(u);
}

}  // namespace nue::legacy::ppc::tool
