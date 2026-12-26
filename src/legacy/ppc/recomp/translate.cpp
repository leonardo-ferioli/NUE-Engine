#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {
constexpr bool (*kGroups[])(Emitter&) = {&emit_branch, &emit_integer, &emit_compare, &emit_rotate, &emit_load_store, &emit_system, &emit_float, &emit_paired,
    &emit_quantized, &emit_vector_integer, &emit_vector_float, &emit_vector_permute, &emit_vector_memory};

bool inside(const Function& f, uint32_t address) { return address - f.address < f.size; }

void find_labels(Emitter& e) {
    for (uint32_t at = e.fn.address; at < e.fn.address + e.fn.size; at += 4) {
        const Insn i = e.unit.insn(at);
        if ((i.op == Op::b || i.op == Op::bc) && !i.link())
            if (const uint32_t to = e.unit.branch_target(i); inside(e.fn, to) && !e.unit.external(to)) e.labels.insert(to);
        if (const auto t = e.unit.jump_tables.find(at); t != e.unit.jump_tables.end())
            for (const uint32_t to : t->second.labels) if (inside(e.fn, to)) e.labels.insert(to);
    }
}
}  // namespace

std::string translate(Unit& unit, const Function& function) {
    Emitter e(unit, function);
    find_labels(e);
    e.text = fmt::format("PPC_FUNC({}) {{\n", function.name);
    if (unit.options.enter_hook) e.line("PPC_ENTER(0x{:X});", function.address);
    for (uint32_t at = function.address; at < function.address + function.size; at += 4) {
        e.i = unit.insn(at);
        if (e.labels.contains(at)) e.text += fmt::format("loc_{:X}:\n", at);
        if (unit.options.comments) e.line("// {}", text(e.i));
        bool done = false;
        for (const auto group : kGroups) if (e.i.op != Op::invalid && group(e)) { done = true; break; }
        if (!done) {
            const std::string what = text(e.i);
            e.problem("cannot translate {}", what);
            e.stop("Unimplemented", at, what);
        }
    }
    // A function whose last instruction goes on runs into the next one.
    const uint32_t end = function.address + function.size;
    const bool leaves = e.i.op == Op::b || e.i.op == Op::rfi || ((e.i.op == Op::bclr || e.i.op == Op::bcctr) && (e.i.rd() & 0x14) == 0x14);
    if (!leaves || e.i.link()) {
        if (const Function* next = unit.function_at(end)) e.line("PPC_TAIL_CALL_FUNC({});", next->name);
        else e.stop("UnresolvedBranch", end, "the code goes on past its last function");
    }
    e.text += "}\n\n";
    return std::move(e.text);
}

}  // namespace nue::legacy::ppc::tool
