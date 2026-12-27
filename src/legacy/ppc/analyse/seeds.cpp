// Where functions start, by what the loader, the configuration and the program itself say. The rule for words of data (placed right after a return, padding or an
// unconditional branch) is that of the Xbox 360 recompiler's `data_function_starts`.
#include "analyse/explore.hpp"
#include "analyse/shapes.hpp"

#include <algorithm>
#include <unordered_map>

#include <fmt/format.h>

namespace nue::legacy::ppc::tool::analysis {

void add_known(Explorer& e) {
    const Program& p = e.unit.program;
    const Options& o = e.unit.options;
    std::unordered_map<uint32_t, uint32_t> sizes(o.functions.begin(), o.functions.end());
    for (const FunctionSeed& f : p.functions) if (f.size) sizes.try_emplace(f.address, f.size);
    const auto outside = [&](uint32_t address) { const auto s = sizes.find(address); e.add_outside(address, s == sizes.end() ? 0 : s->second); };
    for (const auto& i : e.unit.imports) outside(i.first);
    for (const uint32_t address : o.host_functions) outside(address);
    for (const uint32_t address : e.unit.outside) outside(address);

    for (const auto& [address, size] : o.functions) e.add(address, size);
    for (const FunctionSeed& f : p.functions) if (f.size) e.add(f.address, f.size);
    for (const FunctionSeed& f : p.functions) if (!f.size) e.add(f.address);
    if (p.entry) e.add(p.entry);
    for (const std::set<uint32_t>* named : {&o.flat_functions, &o.save_context, &o.restore_context}) for (const uint32_t address : *named) e.add(address);
    // The helpers that the configuration names. Those that look as usual have been found without it.
    const struct { uint32_t address, labels, step; } helpers[] = {
        {o.savegpr_14, 18, 4}, {o.restgpr_14, 18, 4}, {o.savefpr_14, 18, 4}, {o.restfpr_14, 18, 4}, {o.savevr_20, 12, 8}, {o.restvr_20, 12, 8}};
    for (const auto& h : helpers) if (h.address) for (uint32_t k = 0; k < h.labels; ++k) e.add(h.address + k * h.step);
    if (o.restgpr_14) for (uint32_t k = 0; k < 18; ++k) e.restores.insert(o.restgpr_14 + k * 4);
}

// The loader found these words by their relocations, so they do point there. Mostly to functions; some are the entries of a table, or point to what lies between two
// functions and is no code.
void add_pointers(Explorer& e) {
    std::vector<uint32_t> places;
    for (const CodePointer& c : e.unit.program.pointers)
        if (c.target_section != kPpcLinked && e.code.has(c.target) && !e.unit.external(c.target)) places.push_back(c.target);
    std::sort(places.begin(), places.end());
    places.erase(std::unique(places.begin(), places.end()), places.end());
    for (const bool placed : {true, false})                                     // those that look like functions first: they explain some of the others
        for (const uint32_t to : places) {
            if (e.code.is(to, kReached | kTable | kStart) || e.labels.contains(to) || (placed && !placed_like_a_start(e.code, to))) continue;
            if (try_function(e, to).function) { e.add(to); e.run(); }
            else if (!placed) e.notes.push_back(fmt::format("{:08X}: a pointer leads here, and there is no function", to));
        }
}

// Without relocations a word is a pointer when it looks like one. On the Cell a pointer to a function names its descriptor, which is the address of the code and then
// the TOC, so there a word alone means little.
void each_mention(const Explorer& e, bool all, const std::function<void(uint32_t, uint32_t)>& f) {
    const bool descriptors = !all && e.unit.cpu->mode64 && e.unit.program.r2 != 0;
    for (const Section& s : e.unit.program.sections) {
        if (s.execute && !descriptors) continue;                                // constants next to the text, as linkers of the PlayStation 3 put them: a pair is no accident
        const auto word = [&](size_t at) { return uint32_t(s.bytes[at]) << 24 | uint32_t(s.bytes[at + 1]) << 16 | uint32_t(s.bytes[at + 2]) << 8 | s.bytes[at + 3]; };
        for (size_t at = (4 - (s.address & 3)) & 3; at + 4 <= s.bytes.size(); at += 4) {
            const uint32_t to = word(at);
            if (!e.code.has(to) || (descriptors && (at + 8 > s.bytes.size() || word(at + 4) != e.unit.program.r2))) continue;
            f(s.address + uint32_t(at), to);
        }
    }
}

bool add_mentions(Explorer& e, bool data) {
    const bool wide = e.unit.cpu->mode64;
    bool found = false;
    const auto look = [&](uint32_t to) {
        if (e.code.op(to) == Op::invalid || e.code.is(to, kReached | kStart | kTable | kRefused) || e.unit.external(to) || !placed_like_a_start(e.code, to)) return;
        if (!try_function(e, to).function) return e.code.mark(to, kRefused);
        e.add(to);
        e.run();
        found = true;
    };
    if (data) {
        std::set<uint32_t> places;                                              // the lowest first: a function comes before the cases of its switch
        each_mention(e, false, [&](uint32_t at, uint32_t to) { if (!e.in_table(at) && !e.code.is(to, kReached)) places.insert(to); });
        for (const uint32_t to : places) look(to);
    }
    for (size_t n = 0; n < e.made.size(); ++n) {                                // the list grows while this goes on
        const uint32_t to = e.made[n];
        if (wide && !prologue(e.code, to)) continue;                            // there the code makes addresses of descriptors, and this is some number
        if (!e.labels.contains(to) && placed_like_a_start(e.code, to)) e.named.insert(to);
        look(to);
    }
    e.made.clear();
    return found;
}

}  // namespace nue::legacy::ppc::tool::analysis
