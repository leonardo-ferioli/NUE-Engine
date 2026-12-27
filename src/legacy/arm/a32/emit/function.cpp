// A whole function: its instructions in the order of their addresses, with what plan.cpp decided around them.
#include "a32/emit/writer.hpp"

#include <algorithm>
#include <string_view>

namespace nue::legacy::arm::tool::a32 {
namespace {

std::string resume_label(uint32_t address) { return fmt::format("R_{:08X}", address); }

// One statement needs no braces around it, unless it declares something.
bool plain(const std::string& body) {
    if (std::count(body.begin(), body.end(), '\n') != 1) return false;
    const std::string_view text = std::string_view(body).substr(body.find_first_not_of(' '));
    for (const std::string_view begin : {"c.", "A32_", "a32_", "goto "}) if (text.substr(0, begin.size()) == begin) return true;
    return false;
}

void body(Writer& w, const Instr& i) {
    if (i.op == Op::Undefined) { w.line("A32_UNDEFINED(0x{:X}u, 0x{:X}u);", i.pc, i.raw); return; }
    const bool written = emit_branch(w, i) || emit_data(w, i) || emit_multiply(w, i) || emit_memory(w, i) || emit_block(w, i) || emit_system(w, i) || emit_media(w, i) || emit_vfp(w, i);
    if (!written) w.unimplemented(i);
}

// A function that the guest can come back into begins with a choice of the place.
std::string head(const Writer& w, const Plan& plan) {
    const CodeFunction& f = w.function;
    std::string text = fmt::format("A32_FUNC({}) {{\n", f.name);
    if (!plan.landings.empty()) {
        text += w.unit.program.relocatable ? fmt::format("    switch (c.r[15] - {}_base) {{\n", w.unit.program.name) : "    switch (c.r[15]) {\n";
        for (const uint32_t key : plan.landings) {
            const uint32_t at = key & ~1u;
            text += fmt::format("        case 0x{:X}u: goto {};\n", key, plan.steps.at(at).resume ? resume_label(at) : w.label(at));
        }
        text += "    }\n";
    }
    if (f.first() != (f.key & ~1u)) text += fmt::format("    goto {};\n", w.label(f.key & ~1u));
    return text;
}

}  // namespace

void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function, const Facts* facts) {
    Facts own;
    if (!facts) { own = facts_of(unit); facts = &own; }
    const Plan p = plan(unit, image, analysis, function, facts->flags, facts->costs);
    Writer w{unit, image, analysis, function, {}, kNZCV, facts};
    std::string text = head(w, p);
    for (auto it = function.code.begin(); it != function.code.end(); ++it) {
        const auto& [pc, i] = *it;
        const Step& step = p.steps.at(pc);
        const uint32_t next = i.end() | uint32_t(i.thumb);
        if (step.label) text += fmt::format("{}: ;\n", w.label(pc));
        if (unit.options.comments) text += fmt::format("    // {:08X} {}\n", pc, format(i));
        if (step.poll) text += fmt::format("    A32_POLL({}, {});\n", step.spent, w.place(pc | uint32_t(i.thumb)));
        if (step.resume) text += fmt::format("{}: ;\n", resume_label(pc));

        w.text.clear();
        w.live = step.live;
        if (step.when) w.line("A32_SPEND({});", step.when);
        body(w, i);
        if (i.cond != kAlways && !w.text.empty()) text += fmt::format("    if ({}) {{\n{}    }}\n", step.compare ? w.condition(*step.compare, i.cond) : w.condition(i.cond), w.text);
        else if (plain(w.text)) text += w.text.substr(4);
        else if (!w.text.empty()) text += "    {\n" + w.text + "    }\n";

        if (step.after != Step::Nothing) text += step.after == Step::Poll ? fmt::format("    A32_POLL({}, {});\n", step.after_spent, w.place(next)) : fmt::format("    A32_SPEND({});\n", step.after_spent);
        // The next instruction in the text is not always the next one of the guest: a literal pool lies between them, or the code goes on in another function.
        const auto following = std::next(it);
        if (falls(i, transfer(function, i, image)) && (following == function.code.end() || following->first != i.end())) {
            w.text.clear();
            emit_jump(w, pc, next);
            text += w.text.substr(4);
        }
    }
    if (function.code.empty()) text += fmt::format("    A32_UNDEFINED(0x{:X}u, 0u);\n", function.key & ~1u);       // nothing there: going back would only bring the guest here again
    text += "}\n";
    if (unit.options.registers_as_locals) registers_to_locals(function, text);

    unit.code[function.key] = text;
    unit.names[function.key] = function.name;
    const uint32_t low = std::min(function.first(), w.low), high = std::max(function.end(), w.high);
    Extent extent{low, high - low, 0};
    if (unit.options.extents) { const std::span<const uint8_t> bytes = image.program().bytes(low, high - low); extent.crc = crc32(bytes.data(), bytes.size()); }
    const auto entry = [&](uint32_t key) {
        unit.entries.push_back({key, function.name});
        if (unit.options.extents) unit.extents.push_back(extent);
    };
    entry(function.key);
    for (const uint32_t key : p.landings) if (!analysis.find(key)) entry(key);                      // where another function begins, its own row is as good
}

}  // namespace nue::legacy::arm::tool::a32
