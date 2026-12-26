// Everything that goes somewhere, as the analysis says it does (Site).
#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

// A value that goes to pc, as a key. bx, blx and from the ARMv5 on the loads take the state from bit 0; everything else stays in the state it is in.
std::string to_key(const Writer& w, const Instr& i, const std::string& value) {
    const bool exchanges = i.op == Op::Bx || i.op == Op::Blx || ((i.loads() || i.op == Op::Ldm) && w.unit.program.isa != Isa::V4T);
    if (exchanges) return fmt::format("a32_key({})", value);
    return i.thumb ? fmt::format("({}) | 1u", value) : fmt::format("({}) & ~3u", value);
}
void go(Writer& w, const Instr& i, const Site& s, const std::string& value) {
    const CodeFunction* const known = s.target == kUnknown ? nullptr : w.analysis.find(s.target);
    const std::string key = s.target != kUnknown ? w.key(s.target) : value;
    switch (s.way) {
        case Way::Return: w.line("A32_RETURN({});", value); break;
        case Way::ExceptionReturn: w.line("A32_EXCEPTION_RETURN({});", value); break;
        case Way::Call:
            if (known) w.line("A32_CALL({}, 0x{:X}u, 0x{:X}u);", known->name, s.target, s.back);
            else w.line("A32_CALL_KEY({}, 0x{:X}u);", key, s.back);
            break;
        case Way::Jump:
            if (known) w.line("A32_TAIL({});", known->name);
            else w.line("A32_JUMP({});", key);
            break;
        case Way::Switch:
            w.line("const uint32_t to = {};", value);
            w.line("switch (to) {{");
            for (const uint32_t t : std::set<uint32_t>(s.targets.begin(), s.targets.end())) w.line("    case 0x{:X}u: goto {};", t, w.label(t & ~1u));
            w.line("}}");
            w.line("A32_SWITCH_MISS(0x{:X}u, to);", i.pc);
            break;
    }
}

}  // namespace

bool emit_branch(Writer& w, const Instr& i) {
    if (i.op == Op::BlFirst) { w.line("c.r[14] = 0x{:X}u;", i.imm); return true; }
    if (i.op == Op::BlSecond || i.op == Op::BlxSecond) {
        w.line("A32_CALL_KEY({}, 0x{:X}u);", i.op == Op::BlSecond ? fmt::format("(c.r[14] + 0x{:X}u) | 1u", i.imm) : fmt::format("(c.r[14] + 0x{:X}u) & ~3u", i.imm), i.end() | 1);
        return true;
    }
    const auto it = w.function.sites.find(i.pc);
    const Site* const site = it == w.function.sites.end() ? nullptr : &it->second;
    if (i.op == Op::B && !site) {
        const uint32_t to = i.target & ~1u;
        if (!w.function.code.count(to)) { w.line("A32_JUMP(0x{:X}u);", i.target); return true; }
        if (to <= i.pc && w.unit.options.safe_points != SafePoints::None) w.line("A32_POLL(1, 0x{:X}u);", i.target);
        w.line("goto {};", w.label(to));
        return true;
    }
    if (!site) return false;
    if (i.target != kUnknown) { go(w, i, *site, w.key(i.target)); return true; }
    if (i.op == Op::Bx || i.op == Op::Blx) { go(w, i, *site, to_key(w, i, w.reg(i, i.rm))); return true; }
    if (i.op == Op::Ldm) {
        emit_block(w, i);
        go(w, i, *site, site->way == Way::ExceptionReturn ? "v15" : to_key(w, i, "v15"));
        return true;
    }
    if (i.loads()) {
        w.line("const uint32_t a = {};", i.pre ? w.address(i) : w.base_register(i));
        if (i.writeback) w.line("c.r[{}] = {};", i.rn, i.pre ? "a" : w.address(i));
        w.line("const uint32_t loaded = A32_LDR(a);");
        go(w, i, *site, to_key(w, i, "loaded"));
        return true;
    }
    // mov pc, lr; add pc, pc, r0, lsl #2; subs pc, lr, #4: the value without its flags
    Instr value = i;
    value.s = false;
    std::string carry, before;
    const std::string b = w.operand(value, false, carry, before), a = i.rn < 0 ? "" : w.base_register(i);
    std::string text;
    switch (i.op) {
        case Op::Mov: text = b; break;
        case Op::Add: text = a + " + " + b; break;
        case Op::Sub: text = a + " - " + b; break;
        case Op::Bic: text = a + " & ~" + b; break;
        case Op::And: text = a + " & " + b; break;
        case Op::Orr: text = a + " | " + b; break;
        default: w.unimplemented(i); return true;
    }
    go(w, i, *site, site->way == Way::ExceptionReturn ? text : to_key(w, i, text));
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
