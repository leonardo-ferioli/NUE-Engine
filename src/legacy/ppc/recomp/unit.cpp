#include "recomp/unit.hpp"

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

bool open_program(Unit& u, std::string* error) {
    if (!load(u.options.program, u.program, error)) return false;
    u.cpu = &profile(u.program.cpu);
    for (const Import& i : u.program.imports) if (!i.data) u.imports[i.address] = &i;
    for (const Target& t : u.program.targets) if (t.type == 10 || t.type == 11) u.targets[t.at] = &t;      // R_PPC_REL24, R_PPC_REL14
    return true;
}

}  // namespace nue::legacy::ppc::tool
