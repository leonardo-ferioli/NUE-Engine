#include "analyse/analysis.hpp"

namespace nue::legacy::sh::recomp {

// The views that a program can run code through: on the SH-4 everything below 0xE0000000 shows the same 29 bits of physical memory; on the SH-2 of the Saturn the cached and the uncached view (bit 29) of an address
// whose bits 27 and 28 are not connected.
uint32_t code_address(const Program& program, uint32_t section, uint32_t address) {
    const ProgramSection& s = program.sections[section];
    if (address - s.address < s.bytes.size()) return address;
    const bool sh4 = program.profile == Profile::sh4;
    if (address >= (sh4 ? 0xE0000000u : 0x40000000u)) return address;
    const uint32_t at = (address - s.address) & (sh4 ? 0x1FFFFFFFu : 0x07FFFFFFu);
    return at < s.bytes.size() ? s.address + at : address;
}

const GuestFunction* Analysis::resolve(const Program& program, size_t from, uint32_t address) const {
    const auto at = [&](uint32_t section) -> const GuestFunction* {
        const auto found = by_address.find(code_address(program, section, address));
        if (found != by_address.end()) for (size_t i : found->second) if (functions[i].section == section) return &functions[i];
        return nullptr;
    };
    if (const GuestFunction* f = at(functions[from].section)) return f;
    const GuestFunction* only = nullptr;
    for (uint32_t s = 0; s < program.sections.size(); ++s) {
        const GuestFunction* f = program.sections[s].resident ? at(s) : nullptr;
        if (f && only) return nullptr;
        if (f) only = f;
    }
    return only;
}

// Not written yet: finding functions, blocks, literals and jump tables.
Analysis analyse(const Program&, const Config&, Problems& problems) {
    problems.add(0, "the analysis is not written yet");
    return {};
}
bool write_analysis(const std::string&, const Program&, const Analysis&) { return false; }

}  // namespace nue::legacy::sh::recomp
