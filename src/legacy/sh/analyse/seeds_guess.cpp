// What nobody calls by name: callbacks, interrupt handlers, methods, functions that the linker put in and nothing uses. After saturn-recomp and saturnkit (recomp/discover.py: `_pointer_seeds`, `_prologue_seeds`,
// `_address_taken`, `_computed_seeds` with what they refuse; notice in ../licenses/, commits in README.md).
//
// A number is taken for the address of a function by what speaks for it: that the code loads it or stores it, that its neighbours are such numbers too, that it points right behind a jump that always leaves, behind
// data or at the first instruction of a stack frame; and by what the place looks like: no text, no table of addresses, and code that leads nowhere it should not. Records of small numbers do decode for a few
// instructions, so a place that only one thing speaks for has to be eight long.
#include "analyse/seeds.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp::discovery {
namespace {

constexpr size_t kLongEnough = 8, kMostTogether = 4096;

bool is_padding(uint32_t half) { return half == 0x0009 || half == 0; }

// Nothing runs into `a` from above: behind data, behind the slot of a jump that always leaves, with padding between or not, or at the beginning of the section.
bool boundary(const SectionMap& map, uint32_t a) {
    while (map.inside(a - 2) && !map.role(a - 2) && is_padding(map.half(a - 2))) a -= 2;
    if (!map.inside(a - 2)) return true;
    const uint8_t before = map.role(a - 2);
    if (before & (kData | kNotCode)) return true;
    const Instruction& jump = map.at(a - 4);
    return (before & kSlot) && (map.role(a - 4) & kStart) && always_leaves(jump) && jump.op != Op::braf;
}

// The same by what the bytes look like, where nobody has been yet: a jump and its slot, or a word that no instruction has.
bool looks_like_a_boundary(const SectionMap& map, uint32_t a) {
    const Instruction& jump = map.at(a - 4);
    return (jump.valid() && always_leaves(jump)) || (map.inside(a - 2) && !map.at(a - 2).valid()) || (map.inside(a - 4) && !jump.valid());
}

// A text that ends with a zero. Code hardly ever looks like one: most words have a byte above 0x7E, and zeros come early. Two letters and a zero can be code, unless more zeros fill the word as compilers do it.
bool is_text(const SectionMap& map, uint32_t a) {
    for (uint32_t k = 0; k < 64 && map.holds(a + k, 1); ++k) {
        const uint32_t c = map.byte(a + k);
        if (c == 0) {
            if (k >= 3) return true;
            const uint32_t end = (a + k + 4) & ~3u;
            if (k == 0 || !map.holds(a, end - a)) return false;
            for (uint32_t z = a + k; z < end; ++z) if (map.byte(z)) return false;
            return true;
        }
        if (!(c >= 0x20 && c < 0x7F) && c != 9 && c != 10 && c != 13) return false;
    }
    return false;
}

bool points_inside(const SectionMap& map, uint32_t a) { return !(a & 3) && map.holds(a, 4) && map.holds(map.fold(map.word(a)), 1); }
bool is_addresses(const SectionMap& map, uint32_t a) { return points_inside(map, a) && points_inside(map, a + 4); }

// Addresses that are the base of a load with an index somewhere in the section, whether or not the code that does it has been found: tables.
std::set<uint32_t> indexed(const SectionMap& map) {
    std::set<uint32_t> out;
    if (!map.code()) return out;
    for (uint32_t a = map.begin & ~1u; map.inside(a); a += 2) {
        if (map.half(a) >> 12 != 0xD) continue;                  // mov.l @(disp,PC),Rn
        const Instruction& load = map.at(a);
        if (!map.holds(load.target(), 4)) continue;
        const uint32_t value = map.fold(map.word(load.target()));
        if (!map.holds(value, 1)) continue;
        for (uint32_t b = a + 2; b < a + 18; b += 2) {
            const Instruction& i = map.at(b);
            if (!i.valid() || i.is(isa::kBranch)) break;
            const bool uses = i.op == Op::mov_b_load_r0 || i.op == Op::mov_w_load_r0 || i.op == Op::mov_l_load_r0;
            if (uses && i.m == load.n) { out.insert(value); break; }
            if ((i.is(isa::kWritesN) && i.n == load.n) || (i.is(isa::kWritesM) && i.m == load.n) || (i.is(isa::kWritesR0) && load.n == 0)) break;
        }
    }
    return out;
}

// Runs of halfwords that nobody knows: [begin, end).
std::vector<Block> unknown(const SectionMap& map) {
    std::vector<Block> out;
    uint32_t from = 0;
    bool open = false;
    uint32_t a = map.begin;
    for (; map.inside(a); a += 2) {
        const bool known = map.role(a) != 0;
        if (!known && !open) { from = a; open = true; }
        if (known && open) { out.push_back({from, a}); open = false; }
    }
    if (open) out.push_back({from, a});
    return out;
}

// A line of it runs into the beginning of a function that is known. Functions do that now and then, but a number or two that lie before a function do it always.
bool falls_into_another(const SectionMap& map, const Walk& w) {
    for (const Block& b : blocks_of(map, w)) {
        uint32_t last = b.address;
        while (last + length(map.at(last)) < b.end) last += length(map.at(last));
        if (!always_leaves(map.at(last)) && w.tails.count(b.end)) return true;
    }
    return false;
}

}  // namespace

// What a guess may not do, besides what the walk refuses already.
bool Discovery::sound(const Section& s, const Walk& w) const {
    const SectionMap& map = *s.map;
    for (const std::set<uint32_t>* part : {&w.starts, &w.slots}) for (uint32_t a : *part) {
        const Instruction& i = map.at(a);
        if (i.is(isa::kPrivileged)) switch (i.op) {              // what the handlers and the critical sections of ordinary programs are made of
            case Op::stc_sr: case Op::ldc_sr: case Op::stc_l_sr: case Op::ldc_l_sr: case Op::stc_ssr: case Op::ldc_ssr: case Op::stc_l_ssr: case Op::ldc_l_ssr: case Op::stc_spc: case Op::ldc_spc:
            case Op::stc_l_spc: case Op::ldc_l_spc: case Op::stc_vbr: case Op::ldc_vbr: case Op::rte: case Op::sleep: break;
            default: return false;
        }
        if (is_addresses(map, a) && (w.starts.count(a + 6) || w.slots.count(a + 6))) return false;                   // over two addresses in a row
    }
    for (uint32_t a : w.unresolved) if (map.at(a).op == Op::bsrf || map.at(a).op == Op::braf) return false;           // compilers give these a number or a table
    for (const auto& [a, l] : w.literals) if (map.role(a) & kCode) return false;
    return true;
}

bool Discovery::guess(uint32_t section, uint32_t address, Found found, size_t least) {
    Section& s = sections[section];
    if (!s.map->code() || !s.map->inside(address) || s.entries.count(address) || s.rejected.count(address) || s.dropped.count(address)) return false;
    const uint8_t role = s.map->role(address);
    if (role & kStart) return add(section, address, found, in_sure_code(section, address));           // known to be code: only that a function begins there is new
    if (role) return false;

    std::vector<std::pair<uint32_t, uint32_t>> added;
    std::vector<Walk> walks;
    const auto begin = [&](uint32_t where, uint32_t at, Found how, bool strict) {
        sections[where].entries[at] = {how, "", 0, strict, false};
        added.push_back({where, at});
    };
    begin(section, address, found, true);
    bool good = true, too_short = false;
    for (size_t k = 0; good && k < added.size(); ++k) {
        Walk w = follow(added[k].first, added[k].second, {});
        good = !w.starts.empty() && w.bad.empty() && (k || w.nowhere.empty()) && sound(sections[w.section], w) && added.size() < kMostTogether;
        if (!good) break;
        if (k == 0 && (found == Found::pointer || found == Found::scan) && falls_into_another(*sections[w.section].map, w)) { good = false; break; }
        if (k == 0 && w.starts.size() + w.slots.size() < least) { good = false; too_short = true; break; }
        // Everything it calls has to be good as well.
        for (uint32_t to : w.calls) {
            uint32_t where = 0, at = 0;
            if (locate(w.section, to, &where, &at) && !sections[where].entries.count(at) && !(sections[where].map->role(at) & kNotCode)) begin(where, at, Found::call, false);
        }
        walks.push_back(std::move(w));
    }
    if (!good) {
        for (const auto& [where, at] : added) sections[where].entries.erase(at);
        if (!too_short) s.rejected.insert(address);
        return false;
    }
    for (const auto& [where, at] : added) sections[where].fresh.insert(at);
    for (Walk& w : walks) commit(std::move(w));
    return true;
}

bool Discovery::pointers() {
    enum : uint8_t { kLoaded = 1, kNeighbours = 2, kAlone = 4, kComputed = 8 };
    std::map<std::pair<uint32_t, uint32_t>, uint8_t> all;        // (section, address): what speaks for it
    std::vector<std::set<uint32_t>> data(sections.size());
    uint32_t section = 0, at = 0;
    for (uint32_t i = 0; i < sections.size(); ++i) {
        const SectionMap& map = *sections[i].map;
        data[i].merge(indexed(map));
        for (const auto& [address, w] : sections[i].walks) {
            data[i].insert(w.learned.dereferenced.begin(), w.learned.dereferenced.end());
            for (uint32_t v : w.learned.pointers) if (locate(i, v, &section, &at)) all[{section, at}] |= kLoaded;
            for (uint32_t v : w.learned.computed) if (locate(i, v, &section, &at)) all[{section, at}] |= kComputed;
        }
        const auto is_word = [&](uint32_t a) {                   // four bytes of data, or four that nobody knows
            return map.holds(a, 4) && !((map.role(a) | map.role(a + 2)) & (kCode | kNotCode)) && (map.role(a) != 0) == (map.role(a + 2) != 0);
        };
        const auto names = [&](uint32_t a) { return is_word(a) && locate(i, map.word(a), &section, &at); };
        for (uint32_t a = (map.begin + 3) & ~3u; map.holds(a, 4); a += 4) {
            const bool neighbours = names(a - 4) || names(a + 4);
            if (names(a)) all[{section, at}] |= neighbours ? kNeighbours : kAlone;       // `names` last: it leaves the place
        }
    }
    bool any = false;
    for (const auto& [place, why] : all) {
        const SectionMap& map = *sections[place.first].map;
        const uint32_t a = place.second;
        if (map.role(a) || data[place.first].count(a) || sections[place.first].entries.count(a)) continue;
        const bool frame = opens_a_frame(map, a), firm = frame || boundary(map, a);
        size_t least = kLongEnough;
        if (why & (kLoaded | kNeighbours)) {
            // A callback that does nothing is short, and handed over by name.
            if (firm || ((why & kLoaded) && map.holds(a, 4) && map.half(a) == 0x000B && map.half(a + 2) == 0x0009)) least = 0;
        } else if (why & kComputed) {
            if (!firm && !looks_like_a_boundary(map, a)) continue;
            if (firm) least = 0;
        } else {
            if (!firm) continue;
            if (frame) least = 0;
        }
        if (is_text(map, a) || is_addresses(map, a)) { sections[place.first].rejected.insert(a); continue; }
        any |= guess(place.first, a, Found::pointer, least);
    }
    return any;
}

// Code between functions that begins with a stack frame.
bool Discovery::gaps() {
    bool any = false;
    for (uint32_t i = 0; i < sections.size(); ++i) {
        const SectionMap& map = *sections[i].map;
        if (!map.code()) continue;
        const std::vector<Block> runs = unknown(map);
        for (const Block& run : runs) {
            std::vector<uint32_t> places;
            const auto behind_padding = [&](uint32_t a) { while (a < run.end && is_padding(map.half(a))) a += 2; return a; };
            if (const uint32_t a = behind_padding(run.address); a < run.end && boundary(map, a)) places.push_back(a);
            for (uint32_t a = run.address + 4; a < run.end; a += 2) {
                const Instruction& jump = map.at(a - 4);
                if (jump.valid() && always_leaves(jump) && jump.op != Op::braf) places.push_back(behind_padding(a));
            }
            for (uint32_t a : places) {
                if (a >= run.end || map.role(a)) continue;
                // Compilers move an argument or a constant ahead of the frame.
                bool frame = false;
                for (uint32_t k : {0u, 2u, 4u}) frame |= a + k < run.end && opens_a_frame(map, a + k);
                if (frame) any |= guess(i, a, Found::scan, 0);
            }
        }
        if (any) continue;
        // A whole frame of Hitachi's compiler (pushes up to r14, then PR) behind the last zero of a text or the last address of a table, where no jump comes before it.
        for (const Block& run : runs) for (uint32_t a = run.address; a + 2 < run.end; a += 2) {
            if (map.half(a) != 0x2FE6 || map.half(a + 2) != 0x4F22) continue;
            uint32_t first = a;
            while (first - 2 >= run.address && opens_a_frame(map, first - 2) && (map.half(first - 2) & 0xFF0F) == 0x2F06) first -= 2;
            const bool behind = first == run.address || !map.byte(first - 1) || points_inside(map, first - 4);
            if (behind && !map.role(first)) any |= guess(i, first, Found::scan, kLongEnough);
        }
    }
    return any;
}

// Addresses in the middle of code that is known, which something names: the program can come there through a register. Behind a jump that always leaves, or at a stack frame, a function begins there; anywhere else
// the function that has the code gets a label. Addresses that a jump is known to use are places inside a function (a far `jmp`, a table).
bool Discovery::taken() {
    std::set<std::pair<uint32_t, uint32_t>> named, jumped;
    uint32_t section = 0, at = 0;
    bool any = false;
    for (uint32_t i = 0; i < sections.size(); ++i) {
        const SectionMap& map = *sections[i].map;
        for (const auto& [address, w] : sections[i].walks) {
            for (const auto& [jump, to] : w.targets) if (!map.at(jump).is(isa::kCall) && locate(i, to, &section, &at)) jumped.insert({section, at});
            for (const auto& [jump, t] : w.tables) for (uint32_t to : t.targets) jumped.insert({i, to});
            for (uint32_t v : w.learned.pointers) if (locate(i, v, &section, &at)) named.insert({section, at});
            // An address that goes in PR is code, whoever has been there.
            for (uint32_t v : w.learned.landings) if (locate(i, v, &section, &at) && !sections[section].map->role(at)) any |= guess(section, at, Found::pointer, 0);
        }
        const auto names = [&](uint32_t a) { return map.holds(a, 4) && !(map.role(a) & (kCode | kNotCode | kTable)) && locate(i, map.word(a), &section, &at); };
        for (uint32_t a = (map.begin + 3) & ~3u; map.holds(a, 4); a += 4) if ((names(a - 4) || names(a + 4)) && names(a)) named.insert({section, at});
    }
    for (const auto& place : named) {
        Section& s = sections[place.first];
        const uint32_t a = place.second;
        if (!(s.map->role(a) & kStart) || s.entries.count(a) || jumped.count(place)) continue;
        if (boundary(*s.map, a) || opens_a_frame(*s.map, a)) any |= add(place.first, a, Found::pointer, in_sure_code(place.first, a));
        else any |= s.landings.insert(a).second;
    }
    return any;
}

}  // namespace nue::legacy::sh::recomp::discovery
