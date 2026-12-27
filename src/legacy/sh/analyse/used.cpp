#include "analyse/used.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp::discovery {

std::vector<std::vector<ProgramRange>> used_bytes(const Discovery& d, const Analysis& analysis) {
    std::vector<std::vector<ProgramRange>> out(d.sections.size());
    for (uint32_t i = 0; i < d.sections.size(); ++i) {
        const Section& s = d.sections[i];
        const uint32_t begin = s.map->begin, bytes = s.map->bytes;
        std::vector<uint8_t> used(bytes);
        const auto set = [&](uint32_t address, uint32_t size, uint8_t value) {
            const uint64_t from = std::max<uint64_t>(address, begin), to = std::min<uint64_t>(uint64_t(address) + size, uint64_t(begin) + bytes);
            if (from < to) std::fill(used.begin() + ptrdiff_t(from - begin), used.begin() + ptrdiff_t(to - begin), value);
        };
        for (const auto& [address, w] : s.walks) {
            for (uint32_t a : w.starts) set(a, 2, 1);
            for (uint32_t a : w.slots) set(a, 2, 1);
            for (const auto& [a, l] : w.literals) if (taken_as_constant(d, analysis, i, a, l)) set(a, l.bytes, 1);
            for (const auto& [jump, t] : w.tables) for (const ProgramRange& r : t.reads) set(r.address, r.size, 1);
        }
        for (const ProgramRange& r : d.program.sections[i].ignored) set(r.address, r.size, 0);
        if (s.config) for (const ProgramRange& r : s.config->ignored) set(r.address, r.size, 0);
        for (uint32_t a = 0; a < bytes;) {
            if (!used[a]) { ++a; continue; }
            const uint32_t from = a;
            while (a < bytes && used[a]) ++a;
            out[i].push_back({begin + from, a - from});
        }
    }
    return out;
}

}  // namespace nue::legacy::sh::recomp::discovery
