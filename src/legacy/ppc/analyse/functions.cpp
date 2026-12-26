// Where functions begin and end. Owner: package ppc-analysis.
//
// The first version of it: every start the loader or the configuration gives, and every target of a call. A function reaches to the next start, or to the end of
// its section. That is right when the starts are complete, which they are for programs with symbols or relocations.
#include "recomp/unit.hpp"

#include <fmt/format.h>

namespace nue::legacy::ppc::tool {

void find_functions(Unit& u) {
    std::set<uint32_t> starts;
    std::map<uint32_t, uint32_t> sizes = u.options.functions;
    const auto add = [&](uint32_t address) { if (!(address & 3) && u.executable(address) && !u.external(address)) starts.insert(address); };
    add(u.program.entry);
    for (const FunctionSeed& f : u.program.functions) { add(f.address); if (f.size) sizes.emplace(f.address, f.size); }
    for (const CodePointer& c : u.program.pointers) add(c.target);
    for (const auto& [address, size] : u.options.functions) add(address);
    for (const Section& s : u.program.sections) {
        if (!s.execute) continue;
        for (uint32_t at = s.address; at + 4 <= s.address + s.bytes.size(); at += 4) {
            const Insn i = u.insn(at);
            if ((i.op == Op::b || i.op == Op::bc) && i.link()) if (const uint32_t to = u.branch_target(i); to != at + 4) add(to);
        }
    }
    for (auto s = starts.begin(); s != starts.end(); ++s) {
        const Section* section = u.program.find(*s);
        uint32_t end = section->address + uint32_t(section->bytes.size() & ~size_t(3));
        if (const auto next = std::next(s); next != starts.end() && *next < end) end = *next;
        if (const auto known = sizes.find(*s); known != sizes.end() && *s + known->second < end) end = *s + known->second;
        Function f;
        f.address = *s;
        f.size = end - *s;
        f.name = fmt::format("{}_{:08X}", u.program.name, *s);
        f.flat = u.options.flat_functions.contains(*s);
        u.functions.emplace(*s, std::move(f));
    }
    u.jump_tables.insert(u.options.jump_tables.begin(), u.options.jump_tables.end());
}

}  // namespace nue::legacy::ppc::tool
