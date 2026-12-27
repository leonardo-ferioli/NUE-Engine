#include "emit/function.hpp"
#include "emit/emit_text.hpp"

#include <algorithm>

namespace nue::legacy::sm83::recomp {

std::vector<Run> split(const Analysis& analysis, const std::string& prefix, const std::set<Location>& apart, const Limits& limits) {
    std::vector<Run> runs;
    for (const auto& [where, site] : analysis.code) {                                // by window, bank and address
        if (!translated(where, site.instruction)) continue;
        const Run* last = runs.empty() ? nullptr : &runs.back();
        const bool same = last && last->begin().window == where.window && last->begin().bank == where.bank && where.address <= last->end + limits.gap && last->code.size() < limits.instructions && !apart.count(where);
        if (!same) runs.push_back({prefix + print("sm83_%c%03u_%04X", where.window == 0 && where.bank != 0 ? 'w' : 'b', where.bank, where.address), {}, 0});
        Run& run = runs.back();
        run.code.push_back(where);
        run.end = std::max(run.end, unsigned(where.address) + site.instruction.length);
    }
    return runs;
}

std::string emit_function(const Run& run, const Analysis& analysis, const std::set<Location>& apart) {
    Inside inside;
    for (const Location& l : run.code) if (!apart.count(l)) inside.insert(l);

    const Location& first = run.begin();
    std::string out = print("// %02X:%04X to %04X, %zu instructions%s\n", first.bank, first.address, run.end - 1, run.code.size(), apart.count(first) ? ". A hook runs instead" : "");
    out += "void " + run.name + "(Context& c) {\n    switch (c.pc) {";
    for (size_t n = 0; n < run.code.size(); ++n) out += (n % 6 == 0 ? "\n        " : " ") + print("case 0x%04X: goto E_%04X;", run.code[n].address, run.code[n].address);
    out += "\n        default: step(c); return;\n    }\n";

    for (size_t n = 0; n < run.code.size(); ++n) {
        const Location& where = run.code[n];
        const isa::Instruction& i = analysis.code.at(where).instruction;
        const auto name = analysis.names.find(where);
        if (name != analysis.names.end() && !name->second.empty()) out += "    // ---- " + comment(name->second) + "\n";
        std::string line = print("E_%04X: ", where.address) + emit_instruction(where, i, inside);
        if (goes_on(i)) {
            // The label below is the next instruction, unless two decodings of the same bytes lie between each other here, or the function ends.
            const Location next{where.window, where.bank, i.next()};
            const bool here = i.next() >> 14 == where.window && inside.count(next);
            if (!here) line += print(" SM83_LEAVE(0x%04X)", i.next());
            else if (n + 1 == run.code.size() || run.code[n + 1] != next) line += print(" goto L_%04X;", i.next());
        }
        if (line.size() < 100) line.resize(100, ' ');
        out += print("L_%04X: SM83_BOUNDARY(0x%04X)\n", where.address, where.address) + line + " // " + i.text() + "\n";
    }
    return out + "}\n";
}

}  // namespace nue::legacy::sm83::recomp
