// Jump tables. A register that is jumped to holds `loaded`: a word at table + (number + index) * 4, perhaps with something added (tables whose entries count from gp). The comparison that guards the jump is
// among the state's bounds under the same number; it says how many entries there are and which one is the first (a compiler that takes 5 from the number before it compares may take 20 from the table's
// address instead of doing it for the load).
//
// After N64Recomp's src/analysis.cpp (598ce2080004a5672d604dceadbda436045307b7, MIT, Copyright (c) 2024 Wiseguy; licenses/N64Recomp__N64Recomp.txt): where a table without a known size ends.
#include "analyse/extent.hpp"

#include <algorithm>

namespace nue::legacy::mips::recomp::analyser {

namespace {
constexpr uint32_t kMostEntries = 8192;

class Reader {
public:
    Reader(const Image& image, const Code& code, uint32_t section, uint32_t added) : image_(image), code_(code), section_(section), added_(added) {}

    // Entry at `address`. In a program with relocations each one has its own, and that also tells the overlay it means.
    bool entry(uint32_t address, uint32_t* target) const {
        uint32_t word = 0;
        if (!image_.word(section_, address, &word)) return false;
        *target = word + added_;
        if (!code_.has(*target) || !code_.at(*target).valid) return false;
        const ProgramRelocation* r = image_.relocation(section_, address);
        return !r || r->type != RelocationType::abs32 || r->target_section == code_.section;
    }
    bool relocated(uint32_t address) const {
        const ProgramRelocation* r = image_.relocation(section_, address);
        return r && r->type == RelocationType::abs32;
    }
private:
    const Image& image_;
    const Code& code_;
    const uint32_t section_, added_;
};

// `count` entries from `first`, all of them good.
bool read_bounded(const Reader& reader, uint32_t section, uint32_t first, uint32_t count, Table* out) {
    if (!count || count > kMostEntries || (first & 3)) return false;
    Table t;
    t.section = section;
    t.address = first;
    t.bounded = true;
    const bool relocated = reader.relocated(first);
    for (uint32_t n = 0; n < count; ++n) {
        uint32_t target = 0;
        if (!reader.entry(first + n * 4, &target) || reader.relocated(first + n * 4) != relocated) return false;
        t.entries.push_back(target);
    }
    *out = std::move(t);
    return true;
}
}  // namespace

bool find_table(const Image& image, const Code& code, const State& state, const Value& to, uint32_t begin, uint32_t limit, const TableStarts& known, Table* out) {
    if (to.kind != Value::loaded) return false;
    // Overlays have their tables at the same address too: the function's own section first.
    std::vector<uint32_t> places{code.section};
    for (uint32_t n = 0; n < image.program.sections.size(); ++n) if (n != code.section) places.push_back(n);

    bool guarded = false;
    for (const bool weak : {false, true}) {
        for (auto b = state.bounds.rbegin(); b != state.bounds.rend(); ++b) {
            if (b->root != to.root || b->weak != weak) continue;
            guarded = guarded || !weak;
            const uint32_t first = to.table + (to.index - b->index) * 4;
            for (uint32_t section : places) if (read_bounded(Reader(image, code, section, to.add), section, first, b->count, out)) return true;
        }
        if (guarded) return false;                                         // its own check says that this is not a table of this function
    }

    for (uint32_t section : places) {
        const Reader reader(image, code, section, to.add);
        Table t;
        t.section = section;
        t.address = to.table;
        const bool relocated = reader.relocated(to.table);
        for (uint32_t at = to.table, target = 0; t.entries.size() < kMostEntries && reader.entry(at, &target); at += 4) {
            if (target < begin || target >= limit || reader.relocated(at) != relocated) break;
            if (at != to.table && known.count({section, at})) break;
            t.entries.push_back(target);
        }
        if (t.entries.empty()) continue;
        *out = std::move(t);
        return true;
    }
    return false;
}

}  // namespace nue::legacy::mips::recomp::analyser
