// A plain walk for the tests of the emitter: from the places that somebody names, both ways at conditions and past calls. It knows what the configuration says about data, tables and arguments behind a call, and it
// guesses nothing. What the tool finds by itself is the business of analyse/.
#pragma once

#include "emit/emit.hpp"

#include <utility>

namespace nue::legacy::sm83::test {

using Open = std::vector<std::pair<recomp::Location, recomp::Found>>;

inline bool is_data(const recomp::Config& config, const recomp::Location& where) {
    const auto inside = [&](const recomp::Location& from, unsigned bytes) { return where.window == from.window && where.bank == from.bank && where.address >= from.address && where.address < from.address + bytes; };
    for (const recomp::Data& d : config.data) if (inside(d.where, d.size)) return true;
    for (const recomp::Table& t : config.tables) if (inside(t.where, t.entries * 2)) return true;
    return false;
}

inline isa::Instruction instruction_at(const recomp::Config& config, const recomp::Location& where) {
    uint8_t bytes[3] = {};
    for (size_t i = 0; i < 3 && where.offset() + i < config.rom.size(); ++i) bytes[i] = config.rom[where.offset() + i];
    return isa::decode(where.address, bytes);
}

inline void walk(const recomp::Config& config, recomp::Analysis& analysis, Open open) {
    while (!open.empty()) {
        recomp::Location where = open.back().first;
        const recomp::Found found = open.back().second;
        open.pop_back();
        analysis.entries.insert(where);
        while (where.offset() < config.rom.size() && !analysis.code.count(where) && !is_data(config, where)) {
            const isa::Instruction i = instruction_at(config, where);
            if (!(i.flags & isa::kExists)) break;
            analysis.code[where] = {i, found};
            if (!recomp::translated(where, i)) break;              // the rest of it is in the other window: nobody knows what it is
            unsigned next = i.next();
            if (i.flags & isa::kIndirect) analysis.unresolved.push_back({where, "nobody follows HL"});
            else if (i.flags & (isa::kJump | isa::kCall)) {
                const uint16_t to = i.target();
                if (to >> 14 == where.window) open.push_back({{where.window, where.bank, to}, i.flags & isa::kCall ? recomp::Found::call : recomp::Found::jump});
                else if (to < 0x4000) open.push_back({recomp::at(0, to), i.flags & isa::kCall ? recomp::Found::call : recomp::Found::jump});
                else analysis.unresolved.push_back({where, to < 0x8000 ? "nobody knows which bank is at 4000" : "the target is in memory"});
                if (i.flags & isa::kCall) for (const recomp::InlineArguments& a : config.inline_arguments) if (a.routine.address == to) next += a.bytes;
            }
            if (!recomp::goes_on(i) && !(i.flags & (isa::kCall | isa::kStops))) break;
            if (next >> 14 != where.window) break;
            where.address = uint16_t(next);
        }
    }
}

}  // namespace nue::legacy::sm83::test
