// The parts put together: discovery (seeds.hpp) finds the functions, and this turns what it knows into what the emitter gets.
#include "analyse/labels.hpp"
#include "analyse/report.hpp"
#include "analyse/used.hpp"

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

namespace discovery {

static GuestFunction function_of(const Section& s, uint32_t address, const Walk& w) {
    const Entry& e = s.entries.at(address);
    GuestFunction f;
    f.section = w.section;
    f.address = address;
    f.name = e.name;
    f.found = e.found;
    f.blocks = blocks_of(*s.map, w);
    f.labels = labels_of(*s.map, w);
    if (const auto asked = s.asked.find(address); asked != s.asked.end()) f.labels.insert(asked->second.begin(), asked->second.end());
    for (const auto& [jump, t] : w.tables) {
        JumpTable j;
        j.jump = jump;
        j.table = t.table;
        j.view = t.view;
        j.open = t.open;
        if (t.open) j.targets.assign(w.starts.begin(), w.starts.end());
        else for (uint32_t to : t.targets) (w.starts.count(to) ? j.targets : j.outside).push_back(to);
        f.tables.push_back(std::move(j));
    }
    f.targets = w.targets;
    f.nowhere = w.nowhere;
    for (uint32_t to : w.tails) if (const auto other = s.walks.find(to); other != s.walks.end() && other->second.starts.empty()) f.nowhere.insert(to);          // a function that is none
    f.inner = w.learned.inner;
    find_idle(*s.map, w, &f);
    return f;
}

}  // namespace discovery

Analysis analyse(const Program& program, const Config& config, Problems& problems) {
    using namespace discovery;
    Discovery d(program, config, problems);
    d.run();
    Analysis out;
    for (Section& s : d.sections) {
        s.map->forget();                                         // the marks of guesses that did not stay, and of functions as they were before others were found
        for (const auto& [address, w] : s.walks) {
            if (w.starts.empty()) continue;                      // no code: a problem already
            for (uint32_t a : w.starts) s.map->mark(a, 2, kStart);
            for (uint32_t a : w.slots) s.map->mark(a, 2, kSlot);
            for (const auto& [a, l] : w.literals) s.map->mark(a, l.bytes, kLiteral);
            for (const auto* tables : {&w.tables, &w.handlers}) for (const auto& [jump, t] : *tables) for (const ProgramRange& r : t.spans) s.map->mark(r.address, r.size, kTable);
            out.by_address[address].push_back(out.functions.size());
            out.functions.push_back(function_of(s, address, w));
        }
    }
    find_changing_literals(d, &out);
    out.used = used_bytes(d, out);
    out.coverage = coverage_of(d);
    check_labels(out, problems);
    return out;
}

}  // namespace nue::legacy::sh::recomp
