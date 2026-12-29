// A REL for the recompiler: section n of the file is section n of the program, and what its relocations say goes along, for the words in the file say nothing.
#include "nue_legacy/dol/loader/executables.hpp"

#include "nue/core.h"
#include "program/seeds.hpp"
#include "read.hpp"

#include <algorithm>
#include <set>

namespace nue::legacy::dol {
namespace {
using namespace loader;

// A map names sections and a REL numbers them. Both have them in the order of the linker, so the first section of functions in the map is the first with code in the file.
class CodeSections {
public:
    CodeSections(const Rel& rel, std::span<const Symbol> symbols) {
        for (uint32_t n = 0; n < rel.sections.size(); ++n) if (rel.sections[n].execute && rel.sections[n].size) numbers_.push_back(n);
        for (const Symbol& s : symbols)
            if (s.function && std::find(names_.begin(), names_.end(), s.section) == names_.end()) names_.push_back(s.section);
    }
    // The section of a symbol, and its offset there. False: nothing tells which section it is in.
    bool find(const Symbol& s, uint32_t& section, uint32_t& offset) const {
        offset = s.address & 0xFFFFFF;
        if (const uint32_t number = s.address >> 24) {                          // as the recompiler writes a place
            section = number - 1;
            return true;
        }
        const size_t n = size_t(std::find(names_.begin(), names_.end(), s.section) - names_.begin());
        if (numbers_.empty() || (numbers_.size() > 1 && names_.size() != numbers_.size())) return false;
        section = numbers_.size() == 1 ? numbers_[0] : numbers_[n];
        return true;
    }
private:
    std::vector<uint32_t> numbers_;
    std::vector<std::string> names_;
};

bool read_relocations(std::span<const uint8_t> file, const Rel& rel, std::vector<RelRelocation>& all) {
    std::string why;
    if (relocations(file, rel, all, &why)) return true;
    nue_log_write(NUE_LOG_ERROR, "dol_loader", nullptr, 0, "%s", why.c_str());
    return false;
}

void add_relocation(ppc::Program& p, const Rel& rel, const RelRelocation& r) {
    uint32_t section = r.target_section;
    if (r.target_module == 0) section = ppc::kPpcAbsolute;
    // Another module, or a place outside the section it is counted from (the address of an array less one element): what the game's linker writes is read when it is needed.
    else if (r.target_module != rel.id || r.addend > rel.sections[r.target_section].size) section = ppc::kPpcLinked;
    // A word that holds an address of code is a function's, or a case of a switch. The file does not tell whether an address of the program is code; the recompiler does not
    // mind the ones that are not.
    const bool code = section == ppc::kPpcAbsolute || (section < p.sections.size() && p.sections[section].execute && r.addend % 4 == 0 && r.addend < p.sections[section].size);
    if (r.type == kAddr32 && code) p.pointers.push_back({r.offset, r.section, r.addend, section});
    else p.targets.push_back({r.offset, r.section, r.addend, section, r.type});
}
}  // namespace

ppc::Program make_program(std::span<const uint8_t> file, const Rel& rel, ppc::Cpu cpu, std::span<const Symbol> symbols, std::string name) {
    ppc::Program p;
    p.name = identifier(name);
    p.cpu = cpu;
    p.relocatable = true;
    std::vector<RelRelocation> all;
    if (!read_relocations(file, rel, all)) return p;
    for (uint32_t n = 0; n < rel.sections.size(); ++n) {
        const RelSection& s = rel.sections[n];
        if (!within(s.offset, s.offset ? s.size : 0, file.size())) {
            p.sections.clear();
            return p;
        }
        ppc::Section& to = p.sections.emplace_back();
        if (s.size == 0) continue;
        to.size = s.size;
        to.execute = s.execute && s.offset;
        to.write = !to.execute;
        to.name = (to.execute ? ".text" : s.offset ? ".data" : ".bss") + std::to_string(n);
        if (s.offset) to.bytes.assign(file.begin() + s.offset, file.begin() + s.offset + s.size);
    }

    Seeds seeds(p);
    const struct { const char* name; const Rel::Place& at; } own[] = {{"_prolog", rel.prolog}, {"_epilog", rel.epilog}, {"_unresolved", rel.unresolved}};
    for (const auto& f : own) if (f.at.section) seeds.add(f.at.section, f.at.offset, 0, f.name);
    const CodeSections places(rel, symbols);
    size_t nowhere = 0;
    for (const Symbol& s : symbols) {
        uint32_t section = 0, offset = 0;
        if (s.function && !(places.find(s, section, offset) && seeds.add(section, offset, s.size, s.name))) ++nowhere;
    }
    if (nowhere) nue_log_write(NUE_LOG_WARN, "dol_loader", nullptr, 0, "%s: %zu functions of the list are nowhere in the code of the module", p.name.c_str(), nowhere);
    seeds.finish();
    for (const RelRelocation& r : all) add_relocation(p, rel, r);
    return p;
}

size_t add_references(ppc::Program& program, std::span<const uint8_t> file, const Rel& rel) {
    std::vector<RelRelocation> all;
    if (program.relocatable || !read_relocations(file, rel, all)) return 0;
    std::set<uint32_t> known, found;
    for (const ppc::FunctionSeed& f : program.functions) known.insert(f.address);
    for (const RelRelocation& r : all)
        if (r.target_module == 0 && !known.contains(r.addend) && code_at(program, ppc::kPpcAbsolute, r.addend)) found.insert(r.addend);
    for (const uint32_t address : found) program.functions.push_back({address, ppc::kPpcAbsolute, 0, ""});
    return found.size();
}

}  // namespace nue::legacy::dol
