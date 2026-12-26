#include "a32/emit/writer.hpp"
#include "a32/passes/passes.hpp"

namespace nue::legacy::arm::tool::a32 {

std::string Writer::reg(const Instr& i, int n, uint32_t extra) const { return n == 15 ? fmt::format("0x{:X}u", i.pc_read() + extra) : fmt::format("c.r[{}]", n); }
std::string Writer::base_register(const Instr& i) const {
    if (i.rn == 15 && i.thumb) return fmt::format("0x{:X}u", i.has_imm ? (i.pc + 4) & ~3u : i.pc + 4);
    return reg(i, i.rn);
}
std::string Writer::operand(const Instr& i, bool want_carry, std::string& carry, std::string& before) const {
    carry.clear();
    before.clear();
    if (i.has_imm) {
        if (i.rotated) carry = i.imm >> 31 ? "1" : "0";
        return fmt::format("0x{:X}u", i.imm);
    }
    static constexpr const char* kNames[] = {"", "lsl", "lsr", "asr", "ror", "rrx"};
    const char* const name = kNames[size_t(i.shift)];
    if (i.rs >= 0) {                                                                    // pc reads 4 further with a shift by register
        const std::string m = reg(i, i.rm, i.thumb ? 0 : 4), n = fmt::format("(c.r[{}] & 0xFFu)", i.rs);
        if (!want_carry) return fmt::format("a32_{}({}, {})", name, m, n);
        before = fmt::format("uint32_t sc = c.c; const uint32_t so = a32_{}_c({}, {}, sc);", name, m, n);
        carry = "sc";
        return "so";
    }
    const std::string m = reg(i, i.rm);
    const uint32_t n = i.amount;
    switch (i.shift) {
        case Shift::None: return m;
        case Shift::Lsl: carry = fmt::format("({} >> {} & 1)", m, 32 - n); return fmt::format("({} << {})", m, n);
        case Shift::Lsr: carry = fmt::format("({} >> {} & 1)", m, n - 1); return n == 32 ? "0u" : fmt::format("({} >> {})", m, n);
        case Shift::Asr: carry = fmt::format("({} >> {} & 1)", m, n - 1); return fmt::format("uint32_t(int32_t({}) >> {})", m, n == 32 ? 31 : n);
        case Shift::Ror: carry = fmt::format("({} >> {} & 1)", m, n - 1); return fmt::format("a32_ror({}, {})", m, n);
        case Shift::Rrx: carry = fmt::format("({} & 1)", m); return fmt::format("a32_rrx({}, c.c)", m);
    }
    return m;
}
std::string Writer::address(const Instr& i) const {
    const char* const sign = i.add ? "+" : "-";
    if (i.has_imm) return i.imm ? fmt::format("{} {} 0x{:X}u", base_register(i), sign, i.imm) : base_register(i);
    std::string carry, before;
    return fmt::format("{} {} {}", base_register(i), sign, operand(i, false, carry, before));
}
std::string Writer::condition(uint32_t cond) const {
    static constexpr const char* kText[] = {"c.z", "!c.z", "c.c", "!c.c", "c.n", "!c.n", "c.v", "!c.v", "c.c && !c.z", "!c.c || c.z", "c.n == c.v", "c.n != c.v", "!c.z && c.n == c.v",
                                            "c.z || c.n != c.v", "true", "true"};
    return kText[cond & 15];
}
void Writer::unimplemented(const Instr& i) {
    unit.problem("{}: not translated: {:08X} {}", function.name, i.pc, format(i));
    line("A32_UNIMPLEMENTED(0x{:X}u, 0x{:X}u);", i.pc, i.raw);
}

void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function) {
    Writer w{unit, image, analysis, function, {}};
    const std::map<uint32_t, uint32_t> live = live_flags(function, analysis, unit.options.landings == Landings::All || unit.options.safe_points == SafePoints::Blocks);
    std::string text = fmt::format("A32_FUNC({}) {{\n", function.name);
    if (function.first() != (function.key & ~1u)) text += fmt::format("    goto {};\n", w.label(function.key & ~1u));
    for (const auto& [pc, i] : function.code) {
        w.text.clear();
        const auto flags = live.find(pc);
        w.live = flags == live.end() ? uint32_t(kNZCV) : flags->second;
        if (i.op == Op::Undefined) w.line("A32_UNDEFINED(0x{:X}u, 0x{:X}u);", i.pc, i.raw);
        else if (!emit_branch(w, i) && !emit_data(w, i) && !emit_multiply(w, i) && !emit_memory(w, i) && !emit_block(w, i) && !emit_system(w, i) && !emit_media(w, i) && !emit_vfp(w, i)) w.unimplemented(i);
        text += fmt::format("{}: ;", w.label(pc));
        if (unit.options.comments) text += fmt::format("  // {}", format(i));
        text += i.cond == kAlways ? "\n    {\n" : fmt::format("\n    if ({}) {{\n", w.condition(i.cond));
        text += w.text + "    }\n";
        // The next instruction in the text is not always the next one of the guest: a literal pool lies between them.
        if (!function.code.count(i.end())) {
            if (i.op != Op::Undefined && (i.cond != kAlways || !(i.op == Op::B || i.writes_pc()))) text += fmt::format("    A32_JUMP(0x{:X}u);\n", i.end() | uint32_t(i.thumb));
        }
    }
    text += "}\n";
    if (unit.options.registers_as_locals) registers_to_locals(function, text);
    unit.code[function.key] = text;
    unit.names[function.key] = function.name;
    unit.entries.push_back({function.key, function.name});
    if (unit.options.extents) {
        const std::span<const uint8_t> bytes = image.program().bytes(function.first(), function.end() - function.first());
        unit.extents.push_back({function.first(), function.end() - function.first(), crc32(bytes.data(), bytes.size())});
    }
}

}  // namespace nue::legacy::arm::tool::a32
