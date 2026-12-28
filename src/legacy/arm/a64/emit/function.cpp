// One whole function: which of its words are reached, labels, comments, and the way in and out. A function that owns resume points stands in a try block, which others do
// not pay for.
#include "a64/emit/writer.hpp"
#include "a64/passes/passes.hpp"

namespace nue::legacy::arm::tool::a64 {
namespace {

struct Reached {
    std::vector<Insn> code;                     // of the function's words
    std::vector<bool> here;                     // the guest can get to it
    std::set<uint32_t> labels;                  // offsets that something in the function goes to
};

// Follows the ways from the entry and from everything that the analysis says is entered from elsewhere. What nothing gets to is data, padding, or code behind a jump that
// the analysis did not resolve.
Reached follow(const Writer& w, const std::set<uint64_t>& no_return) {
    const CodeFunction& f = w.function;
    Reached r;
    const uint32_t count = f.size / 4;
    for (uint32_t k = 0; k < count; ++k) r.code.push_back(w.image.instruction(f.offset + k * 4));
    r.here.assign(count, false);
    std::vector<uint32_t> wanted;
    const auto go = [&](int64_t offset) {
        if (!f.contains(offset) || (offset & 3)) return;
        const uint32_t k = uint32_t(offset - f.offset) / 4;
        if (k < count && !r.here[k]) { r.here[k] = true; wanted.push_back(k); }
    };
    const auto to_label = [&](int64_t offset) {
        if (f.contains(offset) && !(offset & 3)) r.labels.insert(uint32_t(offset));
        go(offset);
    };
    go(f.offset);
    for (const uint32_t o : f.resumes) to_label(o);
    while (!wanted.empty()) {
        const Insn i = r.code[wanted.back()];
        wanted.pop_back();
        const int64_t next = int64_t(i.offset) + 4;
        if (!i.valid()) continue;
        switch (i.op()) {
            case A64Op::B_uncond: to_label(i.target()); break;
            case A64Op::B_cond: case A64Op::CBZ: case A64Op::CBNZ: case A64Op::TBZ: case A64Op::TBNZ: to_label(i.target()); go(next); break;
            case A64Op::BL: if (i.target() < 0 || !no_return.count(uint64_t(i.target()))) go(f.after_word.count(i.offset) ? next + 4 : next); break;
            case A64Op::BR: case A64Op::RET:
                if (const auto way = f.ways.find(i.offset); way != f.ways.end() && way->second == Way::Switch)
                    if (const auto s = f.switches.find(i.offset); s != f.switches.end()) for (const uint32_t o : s->second) to_label(o);
                break;
            case A64Op::BRK: break;
            default: go(next); break;
        }
    }
    return r;
}

// Words that no compiler minds leaving behind a function's last jump.
bool filler(uint32_t word) { return word == 0 || word == 0xD503201F || word == 0xE7FFDEFE || (word & 0xFFE0001F) == 0xD4200000; }

// Only a function that moves sp can call itself with the sp that one of its own resume points restores. In one that never does, the restored sp is the one it was entered with.
bool moves_sp(const Reached& r) {
    for (size_t k = 0; k < r.code.size(); ++k) {
        if (!r.here[k]) continue;
        const Insn& i = r.code[k];
        switch (i.op()) {
            case A64Op::ADD_imm: case A64Op::SUB_imm: case A64Op::ADD_ext: case A64Op::SUB_ext: case A64Op::AND_imm: case A64Op::ORR_imm: case A64Op::EOR_imm: if (i.bits(4, 0) == 31) return true; break;
            case A64Op::STP_LDP_gen: case A64Op::STP_LDP_fpsimd: if (i.bits(9, 5) == 31 && i.bits(23, 23)) return true; break;
            case A64Op::STRx_LDRx_imm_1: case A64Op::STR_imm_fpsimd_1: case A64Op::LDR_imm_fpsimd_1: if (i.bits(9, 5) == 31) return true; break;
            default: break;
        }
    }
    return false;
}

void instruction(Writer& w, const Insn& i, bool behind_call) {
    if (!i.valid()) {
        // A callee that never comes back leaves what stands behind the call to whatever the linker put there; udf is a stop that somebody wrote. Everything else is a word that the
        // recompiler has to be told about.
        if (behind_call || i.is(A64Op::UDF)) w.unit.note("{}: {:08X} at {:X} stops the guest", w.function.name, i.word, i.offset);
        else w.unit.problem("{}: no instruction at {:X} ({:08X})", w.function.name, i.offset, i.word);
        w.line("A64_STOP(Undefined, {}, 0x{:X}u);", w.image_address(i.offset), i.word);
        return;
    }
    if (emit_flow(w, i) || emit_integer(w, i) || emit_memory(w, i) || emit_atomic(w, i) || emit_system(w, i)) return;
    if (emit_float(w, i) || emit_simd(w, i)) w.forget_named();
    else w.unimplemented(i);
}

}  // namespace

void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function, const Facts* facts) {
    Writer w{unit, image, analysis, function, {}};
    w.facts = facts;
    w.guarded = !function.resumes.empty();
    const Reached r = follow(w, unit.options.no_return);
    std::string body;
    int64_t falls = kNoTarget;                                                                   // where the last word goes on when that is not in the function
    bool behind_call = false;
    uint32_t dropped = 0;
    for (size_t k = 0; k < r.code.size(); ++k) {
        const Insn& i = r.code[k];
        if (!r.here[k]) { dropped += !filler(i.word) && !(k && r.here[k - 1] && function.after_word.count(i.offset - 4)); continue; }
        const bool label = r.labels.count(i.offset);
        if (label) { w.forget(); body += w.label(i.offset) + ": ;\n"; }
        w.text.clear();
        instruction(w, i, behind_call && !label);
        body += unit.options.comments ? fmt::format("    {{  // {:X} {}\n", i.offset, format(i)) : "    {\n";
        body += w.text + "    }\n";
        behind_call = i.is(A64Op::BL) || i.is(A64Op::BLR) || i.is(A64Op::SVC);
        const bool lost = i.is(A64Op::BL) && i.target() >= 0 && unit.options.no_return.count(uint64_t(i.target()));
        const int64_t next = int64_t(i.offset) + (function.after_word.count(i.offset) ? 8 : 4);
        falls = i.valid() && !i.ends_flow() && !lost && !function.contains(next) ? next : kNoTarget;
    }
    if (dropped) unit.note("{}: nothing gets to {} of its {} words", function.name, dropped, r.code.size());
    if (falls != kNoTarget) {                                                                    // on into the next function
        w.text.clear();
        w.go_to(falls);
        body += "    {\n" + w.text + "    }\n";
    }

    bool link = false;
    for (const auto& [offset, way] : function.ways) link = link || way == Way::ReturnOrGo;
    std::string text = fmt::format("A64_FUNC({}) {{\n", function.name);
    if (link) text += "    [[maybe_unused]] const uint64_t link = c.x[30];                 // where the caller waits\n";
    if (w.guarded) {
        // Ours, and of this activation: the ones further in have a lower sp.
        std::string mine = "            switch (at) {\n", cases;
        for (const uint32_t o : function.resumes) if (r.labels.count(o)) {
            cases += fmt::format("            case 0x{:X}: goto {};\n", o, w.label(o));
            mine += fmt::format("            case 0x{:X}:\n", o);
        }
        mine += fmt::format("                if (c.x[31] {} entry) continue;\n                break;\n            default: break;\n            }}\n", moves_sp(r) ? "<" : "<=");
        text += "    const uint64_t entry = c.x[31];\n    uint64_t at = 0;                                               // where a longjmp or an exception of the guest comes back\n";
        if (w.jumps) text += "    uint64_t go = 0;\n";
        text += "    for (;;) {\n        try {\n            switch (at) {\n" + cases + "            default: break;\n            }\n" + body;
        text += fmt::format("        }} catch (const A64Resume& r) {{\n            at = r.target - {}_image;\n{}            throw;\n        }}\n", unit.program.name, mine);
        if (w.jumps) text += fmt::format("        leave:\n            at = go - {}_image;\n{}            A64_JUMP(go);\n", unit.program.name, mine);
        text += "    }\n";
        for (const uint32_t o : w.tails) text += fmt::format("T_{:X}: A64_TAIL({});\n", o, analysis.functions.at(o).name);
    } else text += body;
    text += "}\n";
    if (unit.options.registers_as_locals || unit.options.vectors_as_locals) registers_to_locals(function, unit.options.registers_as_locals, unit.options.vectors_as_locals, text);
    unit.code[function.offset] = text;
    unit.names[function.offset] = function.name;
    unit.entries.push_back({function.offset, function.name});
    for (const uint32_t o : function.resumes) {
        if (r.labels.count(o)) unit.resumes.push_back({o, function.offset});
        else unit.problem("{}: a resume point at {:X}, which is not in the function", function.name, o);
    }
}

}  // namespace nue::legacy::arm::tool::a64
