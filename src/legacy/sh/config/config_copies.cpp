#include "config/config.hpp"

namespace nue::legacy::sh::recomp {

void describe_copies(Config* config) {
    for (const Copy& copy : config->copies) {
        const auto inside = [&](uint32_t address) { return address - copy.from < copy.size; };
        const auto there = [&](uint32_t address) { return address - copy.from + copy.to; };
        SectionConfig more;                                      // what the sections say about the bytes that are copied
        for (const SectionConfig& s : config->sections) {
            if (s.name == copy.name) continue;
            for (const KnownFunction& f : s.functions) if (inside(f.address) && f.address != copy.from) more.functions.push_back({there(f.address), f.size, f.name});
            for (const ProgramRange& r : s.not_code) if (inside(r.address)) more.not_code.push_back({there(r.address), r.size});
            for (const ProgramRange& r : s.ignored) if (inside(r.address)) more.ignored.push_back({there(r.address), r.size});
            for (uint32_t a : s.changing_literals) if (inside(a)) more.changing_literals.insert(there(a));
            for (const auto& [jump, targets] : s.jump_tables) {
                if (!inside(jump)) continue;
                std::vector<uint32_t>& moved = more.jump_tables[there(jump)];
                for (uint32_t t : targets) moved.push_back(inside(t) ? there(t) : t);
            }
        }
        SectionConfig* own = nullptr;
        for (SectionConfig& s : config->sections) if (s.name == copy.name) own = &s;
        if (!own) {
            config->sections.push_back({});
            own = &config->sections.back();
            own->name = copy.name;
            own->address = copy.to;
        }
        own->functions.insert(own->functions.end(), more.functions.begin(), more.functions.end());
        own->not_code.insert(own->not_code.end(), more.not_code.begin(), more.not_code.end());
        own->ignored.insert(own->ignored.end(), more.ignored.begin(), more.ignored.end());
        own->changing_literals.insert(more.changing_literals.begin(), more.changing_literals.end());
        own->jump_tables.insert(more.jump_tables.begin(), more.jump_tables.end());               // its own win
    }
}

}  // namespace nue::legacy::sh::recomp
