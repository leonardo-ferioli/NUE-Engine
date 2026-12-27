#include "emit/out_layout.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::mips::recomp {

Layout::Layout(const Program& program, const Config& config, const Analysis& analysis) : program(program), config(config), analysis(analysis), names_(function_names(program, config, analysis)) {
    relocations_.reserve(program.relocations.size());
    for (const ProgramRelocation& r : program.relocations) relocations_.push_back(&r);
    std::stable_sort(relocations_.begin(), relocations_.end(), [](const ProgramRelocation* a, const ProgramRelocation* b) { return a->section != b->section ? a->section < b->section : a->offset < b->offset; });

    numbers_.assign(program.sections.size(), kNone);
    for (size_t k = 0; k < program.sections.size(); ++k) {
        const ProgramSection& s = program.sections[k];
        if (!s.size || !(s.code || s.relocatable)) continue;
        numbers_[k] = uint32_t(sections_.size());
        sections_.push_back({uint32_t(k), s.bytes.empty() ? s.size : uint32_t(s.bytes.size()), {}});
    }
    for (const ProgramRelocation* r : relocations_) {
        if (numbers_[r->section] == kNone || !moves(*r) || r->type == RelocationType::none) continue;
        std::vector<uint32_t>& list = sections_[numbers_[r->section]].relocated;
        const uint32_t word = r->offset & ~3u;
        if (list.empty() || list.back() != word) list.push_back(word);
    }
    for (size_t k = 0; k < program.imports.size(); ++k) if (program.imports[k].address) imports_.emplace(program.imports[k].address, k);
}

std::string Layout::call(size_t function) const { return (analysis.functions[function].name.empty() ? "" : "::") + names_[function]; }

std::string Layout::place(uint32_t section, uint32_t address) const {
    char text[48];
    if (section == kNone || !program.sections[section].relocatable) {
        std::snprintf(text, sizeof text, "0x%08Xu", address);
        return text;
    }
    std::snprintf(text, sizeof text, "placed, %u, 0x%X)", numbers_[section], address - program.sections[section].address);
    return "MIPS_SECTION_ADDRESS(" + config.prefix + text;
}

const ProgramRelocation* Layout::relocation(uint32_t section, uint32_t address) const {
    const uint32_t offset = address - program.sections[section].address;
    const auto at = std::lower_bound(relocations_.begin(), relocations_.end(), offset, [section](const ProgramRelocation* r, uint32_t o) { return r->section != section ? r->section < section : r->offset < o; });
    return at != relocations_.end() && (*at)->section == section && (*at)->offset == offset ? *at : nullptr;
}

Layout::Target Layout::target(size_t from, uint32_t address, const Instruction* i) const {
    // In which section: a relocation says it; otherwise the one the jump is in, when the address lies there; otherwise the first that covers the address.
    uint32_t section = analysis.functions[from].section;
    const ProgramRelocation* r = i ? relocation(section, i->address) : nullptr;
    if (r && r->type != RelocationType::jump26) r = nullptr;
    if (r) section = r->target_section;
    else if (!inside(section, address)) {
        const ProgramSection* s = program.section_at(address);
        section = s ? uint32_t(s - program.sections.data()) : kNone;
    }
    if (const auto stub = imports_.find(address); stub != imports_.end()) return {Target::Kind::import, stub->second, place(section, address)};
    const GuestFunction* found = nullptr;
    if (r) if (const auto here = analysis.by_address.find(address); here != analysis.by_address.end()) for (size_t k : here->second) if (analysis.functions[k].section == section) found = &analysis.functions[k];
    if (!found) found = analysis.resolve(from, address);
    if (found) return {Target::Kind::function, size_t(found - analysis.functions.data()), place(found->section, found->address)};
    return {Target::Kind::table, 0, place(section, address)};
}

bool Layout::middle(uint32_t address) const {
    if (analysis.by_address.count(address) || imports_.count(address)) return false;
    const ProgramSection* s = program.section_at(address);
    return s && s->code && address - s->address < s->bytes.size();
}

}  // namespace nue::legacy::mips::recomp
