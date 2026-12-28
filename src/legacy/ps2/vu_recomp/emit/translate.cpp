// From a program to its text: analyse/, then emit/ (translate.hpp).
#include "nue_legacy/ps2/vu_recomp/translate.hpp"

#include "emit/text.hpp"
#include "nue_legacy/mips/module.hpp"

#include <algorithm>
#include <set>

namespace nue::legacy::ps2::vu_recomp {

namespace {

std::string at(uint32_t address) {
    Text t;
    t.add("%04X", unsigned(address));
    return t.text;
}

}  // namespace

Translation translate(const ProgramCode& program, const TranslateOptions& options) {
    Translation out;
    const Code code(program);
    out.name = program.name;
    out.unit = code.unit();
    out.start = program.start & code.mask() & ~7u;
    if (out.name.empty()) out.name = program_name(out.unit, out.start, program.begin, program.code);
    if (!code.known(out.start)) {
        out.notes.push_back("there is no code at its start, " + at(out.start));
        return out;
    }
    const Places places(code, out.start, program.targets);
    const Graph graph(code, places, {std::max(options.states, 1u), std::max(options.waits, 1u), std::max(options.nodes, 1u)});

    std::set<uint32_t> pairs, missing, open;
    for (const PlaceNode& n : places.nodes()) {
        (n.known ? pairs : missing).insert(n.place.at);
        if (n.open) open.insert(n.place.at);
    }
    for (const uint32_t a : pairs) {
        const Instruction& i = code.at(a);
        const uint32_t lower_word = i.lower_word;
        if (i.upper == Upper::unknown) out.notes.push_back(at(a) + ": the upper half is no instruction; it does nothing");
        if (i.lower == Lower::unknown) out.notes.push_back(at(a) + ": the lower half is no instruction; it does nothing");
        if (code.unit() == 0 && !(i.upper_word >> 31) && vu::only_unit1(vu::decode(lower_word, i.upper_word).lower)) out.notes.push_back(at(a) + ": the lower half is an instruction of unit 1; it does nothing");
    }
    for (const uint32_t a : open) out.notes.push_back(at(a) + ": a jump through a register: anywhere but to the places that the code shows (and those in " + out.name + ".targets) the program is interpreted from there on");
    for (const uint32_t a : missing) out.notes.push_back(at(a) + ": the program can go there, and the file does not have it");
    if (graph.over()) out.notes.push_back(std::to_string(graph.over()) + " ways lead to more states of the pipelines than were allowed: there it is interpreted");

    out.begin = *pairs.begin();
    out.bytes = *pairs.rbegin() + 8 - out.begin;
    out.hash = mips::code_hash(code.range(out.begin, out.bytes).data(), out.bytes);
    out.pairs = unsigned(pairs.size());
    out.nodes = unsigned(graph.nodes().size());
    out.open_jumps = unsigned(open.size());
    out.missing = unsigned(missing.size());
    out.over = graph.over();
    out.function = options.prefix + out.name;
    out.text = emit_function(out.function, out.name, code, places, graph, out.start, &out.blocks);
    return out;
}

}  // namespace nue::legacy::ps2::vu_recomp
