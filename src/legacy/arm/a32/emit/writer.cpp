#include "a32/emit/writer.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {

std::string Writer::reg(const Instr& i, int n, uint32_t extra) const { return n == 15 ? place(i.pc_read() + extra) : fmt::format("c.r[{}]", n); }
std::string Writer::base_register(const Instr& i) const {
    if (i.rn == 15 && i.thumb) return place(i.has_imm ? (i.pc + 4) & ~3u : i.pc + 4);
    return reg(i, i.rn, i.data() && i.rs >= 0 ? 4 : 0);                                 // pc reads 4 further beside a shift by register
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
    if (i.rs >= 0) {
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
    if (i.target != kUnknown) return place(i.target);                                   // relative to pc
    const char* const sign = i.add ? "+" : "-";
    if (i.has_imm) return i.imm ? fmt::format("{} {} 0x{:X}u", base_register(i), sign, i.imm) : base_register(i);
    std::string carry, before;
    return fmt::format("{} {} {}", base_register(i), sign, operand(i, false, carry, before));
}
std::string Writer::literal(const Instr& i) {
    const uint32_t bytes = i.op == Op::Ldr ? 4 : i.op == Op::Ldrh || i.op == Op::Ldrsh ? 2 : i.op == Op::Ldrb || i.op == Op::Ldrsb ? 1 : 0;
    if (!bytes || i.target == kUnknown || i.target % bytes || !image.constant(i.target, bytes)) return "";
    if (facts) {
        if (facts->imports.count(i.target & ~3u)) return "";
        if (const auto p = facts->pointers.find(i.target & ~3u); p != facts->pointers.end()) return bytes == 4 ? place(p->second) : "";
    }
    low = std::min(low, i.target);
    high = std::max(high, i.target + bytes);
    uint32_t v = image.read(i.target, bytes);
    if (i.op == Op::Ldrsb) v = uint32_t(int32_t(int8_t(v)));
    if (i.op == Op::Ldrsh) v = uint32_t(int32_t(int16_t(v)));
    return fmt::format("0x{:X}u", v);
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

}  // namespace nue::legacy::arm::tool::a32
