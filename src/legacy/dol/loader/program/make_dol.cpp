// A DOL for the recompiler. The file has no names for its sections; the numbers here count the ones in use.
#include "nue_legacy/dol/loader/executables.hpp"

#include "nue/core.h"
#include "program/seeds.hpp"
#include "program/small_data.hpp"
#include "read.hpp"

#include <algorithm>

namespace nue::legacy::dol {
namespace {

// The range of .bss runs over initialised small data. In a ppc::Program every section says what its memory holds, so it is only what lies between the others.
void add_bss(ppc::Program& p, const Dol& dol) {
    std::vector<DolSection> others = dol.sections;
    std::sort(others.begin(), others.end(), [](const DolSection& a, const DolSection& b) { return a.address < b.address; });
    uint64_t at = dol.bss_address;
    const uint64_t end = at + dol.bss_size;
    uint32_t number = 0;
    const auto piece = [&](uint64_t to) {
        if (to > at) p.sections.push_back({".bss" + std::to_string(number++), uint32_t(at), uint32_t(to - at), false, true, {}});
    };
    for (const DolSection& s : others) {
        if (s.address >= end) break;
        piece(s.address);
        at = std::max(at, uint64_t(s.address) + s.size);
    }
    piece(end);
}
}  // namespace

ppc::Program make_program(std::span<const uint8_t> file, const Dol& dol, ppc::Cpu cpu, std::span<const Symbol> symbols, std::string name) {
    using namespace loader;
    ppc::Program p;
    p.name = identifier(name);
    p.cpu = cpu;
    uint32_t text = 0, data = 0;
    for (const DolSection& s : dol.sections) {
        if (!within(s.offset, s.size, file.size())) {
            p.sections.clear();
            return p;
        }
        const std::span<const uint8_t> bytes = file.subspan(s.offset, s.size);
        p.sections.push_back({s.text ? ".text" + std::to_string(text++) : ".data" + std::to_string(data++), s.address, s.size, s.text, !s.text,
                              std::vector<uint8_t>(bytes.begin(), bytes.end())});
    }
    p.entry = dol.entry;
    add_bss(p, dol);

    Seeds seeds(p);
    size_t nowhere = 0;
    for (const Symbol& s : symbols) nowhere += s.function && !seeds.add(ppc::kPpcAbsolute, s.address, s.size, s.name);
    seeds.finish();
    if (nowhere) nue_log_write(NUE_LOG_WARN, "dol_loader", nullptr, 0, "%s: %zu functions of the list are nowhere in the code of the program", p.name.c_str(), nowhere);
    const Bases bases = small_data_bases(p);
    p.r2 = bases.r2;
    p.r13 = bases.r13;
    for (const Symbol& s : symbols) {                                           // what the linker says itself, for a start that is written in another way
        if (!p.r2 && s.name == "_SDA2_BASE_") p.r2 = s.address;
        if (!p.r13 && s.name == "_SDA_BASE_") p.r13 = s.address;
    }
    return p;
}

}  // namespace nue::legacy::dol
