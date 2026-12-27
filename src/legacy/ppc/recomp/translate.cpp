#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {
constexpr bool (*kGroups[])(Emitter&) = {&emit_branch, &emit_integer, &emit_compare, &emit_rotate, &emit_load_store, &emit_system, &emit_float, &emit_paired,
    &emit_quantized, &emit_vector_integer, &emit_vector_float, &emit_vector_permute, &emit_vector_memory};

bool inside(const Function& f, uint32_t address) { return address - f.address < f.size; }

void find_labels(Emitter& e) {
    for (uint32_t at = e.fn.address; at < e.fn.address + e.fn.size; at += 4) {
        const Insn i = e.unit.insn(at);
        if ((i.op == Op::b || i.op == Op::bc) && !i.link() && !e.unit.linked.contains(at))
            if (const uint32_t to = e.unit.branch_target(i); inside(e.fn, to) && !e.unit.external(to)) e.labels.insert(to);
        if (const auto t = e.unit.jump_tables.find(at); t != e.unit.jump_tables.end())
            for (const uint32_t to : t->second.labels) if (inside(e.fn, to)) e.labels.insert(to);
    }
    if (e.fn.flat) {
        e.places = flat_places(e.unit, e.fn);
        e.labels.insert(e.places.begin(), e.places.end());
    }
}

// Whether nothing comes to the instruction after this one from it.
bool goes_away(const Insn& i) {
    switch (i.op) {
        case Op::b: return !i.link();
        case Op::bc: case Op::bclr: case Op::bcctr: return !i.link() && (i.rd() & 0x14) == 0x14;
        case Op::rfi: return true;
        default: return false;
    }
}

// A word this processor does not know: what it is on another one of the family, when it is something there.
std::string stranger(const Insn& i, const Profile& cpu) {
    for (const Cpu other : {Cpu::Cell, Cpu::Gekko})
        if (const Insn known = decode(i.word, i.address, profile(other)); known.op != Op::invalid) return fmt::format("no instruction of {}: {}", cpu.name, text(known));
    return fmt::format("no instruction: 0x{:08X}", i.word);
}
}  // namespace

std::string translate(Unit& unit, const Function& function) {
    if (unit.options.restore_context.contains(function.address)) return fmt::format("PPC_FUNC({}) {{\n\tPPC_RESUME();\n}}\n\n", function.name);
    Emitter e(unit, function);
    find_labels(e);
    // Words that nothing leads to are no code: what lies between two functions, a table, padding. They are translated while they can be, and are nobody's problem.
    bool reached = true;
    const uint32_t end = function.address + function.size;
    for (uint32_t at = function.address; at < end; at += 4) {
        e.i = unit.insn(at);
        if (e.labels.contains(at)) { e.text += fmt::format("loc_{:X}:\n", at); reached = true; }
        if (!reached && e.i.op == Op::invalid) continue;
        const size_t before = e.text.size(), problems = unit.problems.size();
        if (unit.options.comments) e.line("// {}", text(e.i));
        bool done = false;
        if (e.i.op != Op::invalid) for (const auto group : kGroups) if (group(e)) { done = true; break; }
        if (!done) {
            const std::string what = e.i.op == Op::invalid ? stranger(e.i, *unit.cpu) : text(e.i);
            e.problem("{}{}", e.i.op == Op::invalid ? "" : "cannot translate ", what);
            e.stop("Unimplemented", at, what);
        }
        if (!reached && unit.problems.size() != problems) {
            unit.problems.resize(problems);
            e.text.resize(before);
        } else if (goes_away(e.i)) reached = false;
    }
    if (reached) {                                                                  // the last instruction goes on, into the next function
        if (unit.function_at(end) || unit.external(end)) go_to(e, end);
        else e.stop("UnresolvedBranch", end, "the code goes on past its last function");
    }
    const std::string body = std::move(e.text);
    e.text = fmt::format("PPC_FUNC({}) {{\n", function.name);
    if (function.flat) flat_begin(e);
    else if (unit.options.enter_hook) e.line("PPC_ENTER({});", e.place(function.address));
    e.text += body;
    if (function.flat) flat_end(e);
    e.text += "}\n\n";
    return std::move(e.text);
}

}  // namespace nue::legacy::ppc::tool
