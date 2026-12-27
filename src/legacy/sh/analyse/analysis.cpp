#include "analyse/analysis.hpp"

namespace nue::legacy::sh::recomp {

const GuestFunction* Analysis::resolve(const Program& program, size_t from, uint32_t address) const {
    const auto found = by_address.find(address);
    if (found == by_address.end()) return nullptr;
    for (size_t i : found->second) if (functions[i].section == functions[from].section) return &functions[i];
    const GuestFunction* only = nullptr;
    for (size_t i : found->second) if (program.sections[functions[i].section].resident) { if (only) return nullptr; only = &functions[i]; }
    return only;
}

// Not written yet: finding functions, blocks, literals and jump tables.
Analysis analyse(const Program&, const Config&, Problems& problems) {
    problems.add(0, "the analysis is not written yet");
    return {};
}
bool write_analysis(const std::string&, const Program&, const Analysis&) { return false; }

}  // namespace nue::legacy::sh::recomp
