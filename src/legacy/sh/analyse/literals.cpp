#include "analyse/literals.hpp"

namespace nue::legacy::sh::recomp::discovery {

void find_changing_literals(const Discovery& d, Analysis* out) {
    std::vector<std::map<uint32_t, uint8_t>> pools(d.sections.size());                  // address and bytes, by section
    for (uint32_t i = 0; i < d.sections.size(); ++i) {
        for (const auto& [address, w] : d.sections[i].walks) for (const auto& [a, l] : w.literals) { uint8_t& bytes = pools[i][a]; if (l.bytes > bytes) bytes = l.bytes; }
        if (d.sections[i].config) for (uint32_t a : d.sections[i].config->changing_literals) out->changing_literals.insert({i, a});
    }
    const auto stored = [&](uint32_t section, uint32_t a, uint32_t bytes) {
        const std::map<uint32_t, uint8_t>& pool = pools[section];
        for (auto at = pool.lower_bound(a - 3); at != pool.end() && at->first < a + bytes; ++at) if (at->first + at->second > a) out->changing_literals.insert({section, at->first});
    };
    for (uint32_t i = 0; i < d.sections.size(); ++i) for (const auto& [address, w] : d.sections[i].walks) for (const ProgramRange& s : w.learned.stores) {
        const uint32_t here = d.sections[i].map->fold(s.address);
        if (d.sections[i].map->holds(here, 1)) { stored(i, here, s.size); continue; }
        for (uint32_t j = 0; j < d.sections.size(); ++j) {       // another program's code: whichever of them is there
            const uint32_t there = d.sections[j].map->fold(s.address);
            if (d.sections[j].map->holds(there, 1)) stored(j, there, s.size);
        }
    }
    // Code that the program copies: what it writes in the original before it does is in the copy as well.
    for (const Copy& copy : d.config.copies) for (uint32_t to = 0; to < d.sections.size(); ++to) {
        const ProgramSection& section = d.program.sections[to];
        if (section.name != copy.name || section.address != copy.to) continue;
        std::vector<uint32_t> written;
        for (const auto& [from, address] : out->changing_literals) if (from != to && address - copy.from < copy.size) written.push_back(copy.to + (address - copy.from));
        for (uint32_t address : written) out->changing_literals.insert({to, address});
    }
}

bool taken_as_constant(const Discovery& d, const Analysis& analysis, uint32_t section, uint32_t address, const Literal& literal) {
    const SectionConfig* c = d.sections[section].config;
    return literal.constant && !(c && c->literals_change) && !analysis.changing_literals.count({section, address});
}

}  // namespace nue::legacy::sh::recomp::discovery
