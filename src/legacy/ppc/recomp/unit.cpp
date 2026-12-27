#include "recomp/unit.hpp"

#include <fmt/format.h>

namespace nue::legacy::ppc::tool {

bool Unit::word(uint32_t address, uint32_t& value) const {
    const std::span<const uint8_t> b = program.bytes(address, 4);
    if (b.empty()) return false;
    value = uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3];
    return true;
}
Insn Unit::insn(uint32_t address) const {
    uint32_t w = 0;
    if (!word(address, w)) return Insn{0, address, Op::invalid};
    return decode(w, address, *cpu);
}
bool Unit::executable(uint32_t address) const { const Section* s = program.find(address); return s && s->execute && address - s->address < s->bytes.size(); }
const Function* Unit::function_at(uint32_t address) const { const auto f = functions.find(address); return f == functions.end() ? nullptr : &f->second; }
const Function* Unit::function_around(uint32_t address) const {
    auto f = functions.upper_bound(address);
    if (f == functions.begin()) return nullptr;
    --f;
    return address - f->second.address < f->second.size ? &f->second : nullptr;
}

uint32_t Unit::section_of(uint32_t address) const {
    uint32_t ended = uint32_t(program.sections.size());
    for (uint32_t n = 0; n < program.sections.size(); ++n) {
        const Section& s = program.sections[n];
        if (address - s.address < s.size) return n;
        if (s.size && address - s.address == s.size) ended = n;             // the address after the last instruction: where a call at the end returns to
    }
    return ended;
}
std::string Unit::place(uint32_t address) const {
    if (program.relocatable)
        if (const uint32_t n = section_of(address); n < program.sections.size()) return fmt::format("({}_bases[{}] + 0x{:X}u)", program.name, n, address - program.sections[n].address);
    return fmt::format("0x{:X}", address);
}

bool open_program(Unit& u, std::string* error) {
    if (!load(u.options.program, u.program, error)) return false;
    u.cpu = &profile(u.program.cpu);
    u.hash = code_hash(u.program);
    if (u.program.relocatable && !place_sections(u, error)) return false;
    for (const Import& i : u.program.imports) if (!i.data) u.imports[i.address] = &i;
    for (const Target& t : u.program.targets) {
        const bool branch = t.type == 2 || (t.type >= 7 && t.type <= 13);       // R_PPC_ADDR24, _ADDR14 and _REL14 with their two hints, _REL24
        if (branch) u.targets[t.at] = &t;
        if (t.target_section == kPpcLinked && t.type != 1) {
            u.linked.insert(t.at & ~3u);
            if (!branch) u.immediates[t.at & ~3u] = &t;                         // not the number in the image
        }
    }
    return true;
}

}  // namespace nue::legacy::ppc::tool
