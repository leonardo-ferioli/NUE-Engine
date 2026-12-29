#include "program/seeds.hpp"

#include <algorithm>

namespace nue::legacy::dol::loader {

std::string identifier(std::string_view name) {
    std::string s;
    for (const char c : name) s += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_';
    if (s.empty()) return "game";
    return s[0] >= '0' && s[0] <= '9' ? "m" + s : s;
}

namespace {
const ppc::Section* section_of(const ppc::Program& program, uint32_t section, uint32_t address) {
    if (section == ppc::kPpcAbsolute) return program.find(address);
    return section < program.sections.size() ? &program.sections[section] : nullptr;
}
}  // namespace

bool code_at(const ppc::Program& program, uint32_t section, uint32_t address) {
    const ppc::Section* const s = section_of(program, section, address);
    return s && s->execute && address % 4 == 0 && address - s->address < s->bytes.size();
}

bool Seeds::add(uint32_t section, uint32_t address, uint32_t size, std::string_view name) {
    if (!code_at(program_, section, address)) return false;
    const ppc::Section& s = *section_of(program_, section, address);
    if (size > s.bytes.size() - (address - s.address)) size = 0;                // a list for another version of the program: the analysis finds the end
    ppc::FunctionSeed& f = all_[{section, address}];
    f.address = address;
    f.section = section;
    f.size = std::max(f.size, size & ~3u);
    if (f.name.empty()) f.name = name;
    return true;
}

void Seeds::finish() {
    program_.functions.clear();
    for (auto& [place, f] : all_) program_.functions.push_back(std::move(f));
}

}  // namespace nue::legacy::dol::loader
