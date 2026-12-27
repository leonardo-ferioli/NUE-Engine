#include "analyse/analyser.hpp"

namespace nue::legacy::mips::recomp {

const GuestFunction* Analysis::resolve(size_t from, uint32_t address) const {
    const auto found = by_address.find(address);
    if (found == by_address.end()) return nullptr;
    for (size_t i : found->second) if (functions[i].section == functions[from].section) return &functions[i];
    return found->second.size() == 1 ? &functions[found->second[0]] : nullptr;
}

Analysis analyse(const Program& program, const Config& config, Problems& problems) { return analyser::Analyser(program, config, problems).run(); }

}  // namespace nue::legacy::mips::recomp
