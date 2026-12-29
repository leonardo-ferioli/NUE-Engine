// The lists of a REL: eight bytes each, how far the place lies behind the last one, a type, a section of the module it is about, and an offset in that section. What is
// written for each type is what the console's OSLink writes; decomp-toolkit's rel.rs reads the same lists (LICENSE-decomp-toolkit.md).
#include "nue_legacy/dol/loader/executables.hpp"

#include "read.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dol {
namespace {
constexpr uint32_t kNowhere = 0xFFFFFFFF;

bool halfword(uint32_t type) { return type >= kAddr16 && type <= kAddr16Ha; }

// `distance` for the bits of `field`, when a branch with this many bits gets that far.
bool branch(uint8_t* word, int32_t distance, int32_t reach, uint32_t field) {
    if (distance % 4 || distance < -reach || distance >= reach) return false;
    ppc::to_be<uint32_t>(word, (ppc::from_be<uint32_t>(word) & ~field) | (uint32_t(distance) & field));
    return true;
}
}  // namespace

bool relocations(std::span<const uint8_t> file, const Rel& rel, std::vector<RelRelocation>& out, std::string* error) {
    using namespace loader;
    out.clear();
    std::vector<RelRelocation> all;
    std::vector<uint32_t> seen;
    for (const RelImport& import : rel.imports) {
        if (std::find(seen.begin(), seen.end(), import.module) != seen.end()) continue;         // OSLink takes the first list of a module and never looks for another
        seen.push_back(import.module);
        uint32_t section = kNowhere;
        uint64_t place = 0;
        for (uint64_t at = import.offset;; at += 8) {
            if (!within(at, 8, file.size())) return give(error, "REL: module %u: the relocations against module %u have no end", rel.id, import.module);
            const uint32_t distance = be16(file, size_t(at)), type = file[size_t(at) + 2], other = file[size_t(at) + 3], addend = be32(file, size_t(at) + 4);
            if (type == kEnd) break;
            place += distance;                                                  // of every type, also of those that write nothing
            if (type == kSection) {
                if (other >= rel.sections.size()) return give(error, "REL: module %u: relocations for section %u, and it has %zu", rel.id, other, rel.sections.size());
                section = other;
                place = 0;
                continue;
            }
            if (type == kNone || type == kNop || type == kMarkRef) continue;
            if (type > kRel14NotTaken) return give(error, "REL: module %u: a relocation of type %u at %llX of the file", rel.id, type, static_cast<unsigned long long>(at));
            if (section == kNowhere) return give(error, "REL: module %u: the relocations against module %u name no section", rel.id, import.module);
            const RelSection& s = rel.sections[section];
            if (s.offset == 0 || !within(place, halfword(type) ? 2 : 4, s.size))
                return give(error, "REL: module %u: a relocation at %llX of section %u, which has %X bytes in the file", rel.id, static_cast<unsigned long long>(place), section, s.offset ? s.size : 0);
            if (import.module == rel.id && other >= rel.sections.size()) return give(error, "REL: module %u: a relocation to its section %u, and it has %zu", rel.id, other, rel.sections.size());
            all.push_back({RelType(type), uint8_t(section), uint32_t(place), import.module, uint8_t(other), addend});
        }
    }
    out = std::move(all);
    return true;
}

bool relocate(RelType type, uint8_t* word, uint32_t place, uint32_t target) {
    switch (type) {
        case kNone: case kNop: case kSection: case kEnd: case kMarkRef: return true;
        case kAddr32: ppc::to_be<uint32_t>(word, target); return true;
        case kAddr16: case kAddr16Lo: ppc::to_be<uint16_t>(word, uint16_t(target)); return true;
        case kAddr16Hi: ppc::to_be<uint16_t>(word, uint16_t(target >> 16)); return true;
        case kAddr16Ha: ppc::to_be<uint16_t>(word, uint16_t((target >> 16) + (target >> 15 & 1))); return true;     // the lower half counts as signed when it is added
        case kAddr24: return branch(word, int32_t(target), 1 << 25, 0x03FFFFFC);
        case kAddr14: case kAddr14Taken: case kAddr14NotTaken: return branch(word, int32_t(target), 1 << 15, 0xFFFC);   // the hint stays as the compiler wrote it
        case kRel24: return branch(word, int32_t(target - place), 1 << 25, 0x03FFFFFC);
        case kRel14: case kRel14Taken: case kRel14NotTaken: return branch(word, int32_t(target - place), 1 << 15, 0xFFFC);
    }
    return false;
}

}  // namespace nue::legacy::dol
