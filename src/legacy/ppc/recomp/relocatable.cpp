// A relocatable program (REL) has sections without addresses: the game puts them where it finds memory, and links them there while it runs. The recompiler wants
// one address for each instruction, so section n gets (n + 1) << 24 in here, and the image is linked to these places as the game's linker would do it. Nothing of
// that reaches the generated code (Unit::place).
#include "recomp/unit.hpp"

#include <fmt/format.h>

namespace nue::legacy::ppc::tool {
namespace {
constexpr uint32_t kLargest = 1u << kSectionBits;
constexpr size_t kMost = 126;                                                    // the addresses stay below 0x80000000, where the memory of these consoles begins

uint8_t* bytes_at(Program& p, uint32_t address, uint32_t count) {               // null: not in the file
    const std::span<const uint8_t> b = p.bytes(address, count);
    return b.empty() ? nullptr : const_cast<uint8_t*>(b.data());
}
void put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v); }
void put32(uint8_t* p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v); }
uint32_t get32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

// The distance of a branch, when it reaches; the target is in unit.targets in any case.
void link_branch(uint8_t* p, uint32_t at, uint32_t target, bool wide) {
    const uint32_t mask = wide ? 0x03FFFFFCu : 0x0000FFFCu, w = get32(p);
    const int64_t distance = int64_t(target) - int64_t(at), reach = wide ? 1 << 25 : 1 << 15;
    if (distance >= -reach && distance < reach) put32(p, (w & ~(mask | 2u)) | (uint32_t(distance) & mask));
}
}  // namespace

bool place_sections(Unit& u, std::string* error) {
    Program& p = u.program;
    const auto give = [&](const std::string& what) { if (error) *error = p.name + ": " + what; return false; };
    if (p.sections.size() > kMost) return give(fmt::format("{} sections, more than a relocatable program can have", p.sections.size()));
    for (size_t n = 0; n < p.sections.size(); ++n) {
        Section& s = p.sections[n];
        if (s.address != 0) return give(fmt::format("section {} of a relocatable program has an address", n));
        if (s.size >= kLargest) return give(fmt::format("section {} is larger than 16 MB", n));
        s.address = section_place(uint32_t(n));
    }
    // An offset in a section becomes an address. What already is one, or is known to the game's linker only, stays.
    const auto fits = [&](uint32_t section, uint32_t offset) { return section < p.sections.size() && offset <= p.sections[section].size; };
    const auto move = [&](uint32_t& section, uint32_t& address) {
        if (section == kPpcAbsolute || section == kPpcLinked) return true;
        if (!fits(section, address)) return false;
        address += section_place(section);
        section = kPpcAbsolute;
        return true;
    };

    p.entry = 0;
    for (FunctionSeed& f : p.functions) if (!move(f.section, f.address)) return give(fmt::format("function {} is outside the sections", f.name));
    for (CodePointer& c : p.pointers) {
        const uint32_t at = c.at;
        if (!move(c.section, c.at) || !move(c.target_section, c.target)) return give(fmt::format("the pointer at offset {:X} is outside the sections", at));
        if (c.target_section == kPpcAbsolute) if (uint8_t* b = bytes_at(p, c.at, 4)) put32(b, c.target);
    }
    for (Target& t : p.targets) {
        const uint32_t offset = t.at;
        const bool own = t.target_section != kPpcAbsolute && t.target_section != kPpcLinked;
        if (t.section == kPpcAbsolute || t.section == kPpcLinked || !move(t.section, t.at) || (own && !fits(t.target_section, t.target)))
            return give(fmt::format("the relocation at offset {:X} is outside the sections", offset));
        const uint32_t target = own ? t.target + section_place(t.target_section) : t.target;
        const bool linked = t.target_section == kPpcLinked;
        const Section& section = p.sections[(t.at >> kSectionBits) - 1];
        switch (t.type) {
            case 1:                                                             // ADDR32: a word
                if (uint8_t* b = bytes_at(p, t.at, 4); b && !linked) put32(b, target);
                break;
            case 3: case 4: case 5: case 6: {                                   // ADDR16, _LO, _HI, _HA: a halfword, of an instruction or of data
                const uint32_t value = t.type == 6 ? (target + 0x8000u) >> 16 : t.type == 5 ? target >> 16 : target;
                const uint32_t half = section.execute ? t.at | 2u : t.at;
                if (uint8_t* b = bytes_at(p, half, 2); b && !linked) put16(b, value);
                if (section.execute && own) u.immediates[t.at & ~3u] = &t;      // keeps section and offset: Emitter::immediate() writes them out
                break;
            }
            case 2: case 7: case 8: case 9: case 10: case 11: case 12: case 13: // ADDR24, ADDR14, REL24, REL14
                t.target = linked ? 0 : target;
                if (own) t.target_section = kPpcAbsolute;
                else if (!linked) {
                    if (const uint32_t n = target >> kSectionBits; n >= 1 && n <= p.sections.size()) return give(fmt::format("a branch to {:08X}, which the recompiler uses itself", target));
                    u.outside.insert(target);
                }
                if (uint8_t* b = bytes_at(p, t.at, 4); b && !linked) link_branch(b, t.at, target, t.type == 2 || t.type == 10);
                break;
            default:
                u.problem(fmt::format("{:08X}: a relocation of type {}, which nobody translates", t.at, t.type));
        }
    }
    return true;
}

}  // namespace nue::legacy::ppc::tool
