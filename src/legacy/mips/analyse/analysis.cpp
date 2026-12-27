#include "analyse/analysis.hpp"

namespace nue::legacy::mips::recomp {

const GuestFunction* Analysis::resolve(size_t from, uint32_t address) const {
    const auto found = by_address.find(address);
    if (found == by_address.end()) return nullptr;
    for (size_t i : found->second) if (functions[i].section == functions[from].section) return &functions[i];
    return found->second.size() == 1 ? &functions[found->second[0]] : nullptr;
}

// Not written yet: finding functions, labels and jump tables.
Analysis analyse(const Program&, const Config&, Problems& problems) {
    problems.add(0, "the analysis is not written yet");
    return {};
}
bool write_analysis(const std::string&, const Program&, const Analysis&) { return false; }

}  // namespace nue::legacy::mips::recomp
