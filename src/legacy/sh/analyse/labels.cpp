#include "analyse/labels.hpp"

#include <cstdio>

namespace nue::legacy::sh::recomp::discovery {

std::set<uint32_t> labels_of(const SectionMap& map, const Walk& w) {
    std::set<uint32_t> out;
    const std::vector<Block> blocks = blocks_of(map, w, &out);
    if (!blocks.empty() && blocks[0].address != w.address) out.insert(w.address);
    for (const auto& [a, how] : w.reached) if ((how & (kJumped | kReturned)) && w.starts.count(a)) out.insert(a);
    for (uint32_t a : w.starts) {
        const Instruction& i = map.at(a);
        const bool stops = i.op == Op::sleep || i.op == Op::trapa || i.op == Op::ldc_sr || i.op == Op::ldc_l_sr || i.op == Op::pref;
        if (stops && w.starts.count(a + 2)) out.insert(a + 2);   // in a delay slot none of them stops
    }
    for (const auto& [jump, t] : w.tables) if (t.open) out.insert(w.starts.begin(), w.starts.end());
    return out;
}

// The function that the run time finds for an address of the section.
static const Walk* owner(const Section& s, uint32_t a) {
    for (auto at = s.walks.upper_bound(a); at != s.walks.begin();) if (!(--at)->second.starts.empty()) return &at->second;
    return nullptr;
}

// The end of the line of code that begins at `a`.
static uint32_t end_of_line(const SectionMap& map, const Walk& w, uint32_t a) {
    while (w.starts.count(a)) {
        const Instruction& i = map.at(a);
        a += length(i);
        if (always_leaves(i)) break;
    }
    return a;
}

bool split(Discovery& d) {
    std::vector<std::set<uint32_t>> begin(d.sections.size());    // new functions
    const auto wanted = [&](uint32_t section, uint32_t a) {
        Section& s = d.sections[section];
        const Walk* o = owner(s, a);
        if (o && o->address == a) return;
        if (o && o->starts.count(a)) s.asked[o->address].insert(a);
        else if (s.map->role(a) & kStart) begin[section].insert(a);
    };
    for (Section& s : d.sections) s.asked.clear();
    for (uint32_t i = 0; i < d.sections.size(); ++i) {
        Section& s = d.sections[i];
        for (const auto& [address, w] : s.walks) {
            uint32_t behind = 0;                                 // the line that becomes a function takes its labels with it: they are looked at again when it has been followed
            for (uint32_t l : labels_of(*s.map, w)) {
                if (l == address || l < behind) continue;
                const Walk* o = owner(s, l);
                if (o == &w) continue;
                if (o && o->starts.count(l)) { s.asked[o->address].insert(l); continue; }
                begin[i].insert(l);
                behind = end_of_line(*s.map, w, l);
            }
            // Addresses that the program returns to by itself.
            uint32_t section = 0, at = 0;
            for (uint32_t v : w.learned.landings) if (d.locate(i, v, &section, &at)) wanted(section, at);
        }
        for (uint32_t a : s.landings) wanted(i, a);
    }
    bool any = false;
    for (uint32_t i = 0; i < d.sections.size(); ++i) for (uint32_t a : begin[i]) any |= d.add(i, a, Found::tail, d.in_sure_code(i, a));
    return any;
}

void check_labels(const Analysis& analysis, Problems& problems) {
    const std::vector<GuestFunction>& all = analysis.functions;  // by section, then by address
    for (size_t first = 0; first < all.size();) {
        size_t last = first;
        while (last < all.size() && all[last].section == all[first].section) ++last;
        for (size_t f = first; f < last; ++f) for (uint32_t l : all[f].labels) {
            size_t o = last;
            for (size_t low = first, high = last; low < high;) {  // the last one that begins at or before it
                const size_t middle = low + (high - low) / 2;
                if (all[middle].address <= l) { o = middle; low = middle + 1; } else high = middle;
            }
            if (o != last && (all[o].address == l || all[o].labels.count(l))) continue;
            char text[96];
            std::snprintf(text, sizeof text, "a label of the function at %08X that would not be found when the program comes back to it", unsigned(all[f].address));
            problems.add(l, text);
        }
        first = last;
    }
}

}  // namespace nue::legacy::sh::recomp::discovery
