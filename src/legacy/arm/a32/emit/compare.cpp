// A comparison and the condition behind it as one expression: `cmp r0, #5` and `bcc` become `if (c.r[0] < 0x5u)`. Only the text; plan.cpp decides when nobody else needs
// the flags. An instruction that computes something and sets the flags beside it has its result to ask: `subs r2, r2, #1` and `bne`: `if (c.r[2] != 0u)`.
#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {
enum Cond : uint32_t { Eq, Ne, Cs, Cc, Mi, Pl, Vs, Vc, Hi, Ls, Ge, Lt, Gt, Le };
bool about_the_result(uint32_t cond) { return cond == Eq || cond == Ne || cond == Mi || cond == Pl; }        // it reads Z or N
}  // namespace

bool can_compare(const Instr& before, uint32_t cond) {
    if (cond > Le) return false;
    if (before.op == Op::Cmp || before.op == Op::Cmn) return cond != Vs && cond != Vc;
    if (before.op == Op::Tst || before.op == Op::Teq) return about_the_result(cond);
    if (before.data() || before.op == Op::Mul || before.op == Op::Mla) return before.s && before.rd >= 0 && before.rd < 15 && about_the_result(cond);
    return false;
}

std::string Writer::condition(const Instr& before, uint32_t cond) const {
    std::string carry, statement;
    if (!before.compares()) {
        const std::string r = reg(before, before.rd);
        return cond == Eq ? r + " == 0u" : cond == Ne ? r + " != 0u" : cond == Mi ? fmt::format("int32_t({}) < 0", r) : fmt::format("int32_t({}) >= 0", r);
    }
    const std::string a = base_register(before), b = operand(before, false, carry, statement);
    static constexpr const char* kOperators[] = {"==", "!=", ">=", "<", "<", ">=", "", "", ">", "<=", ">=", "<", ">", "<="};
    const char* const is = kOperators[cond];
    if (before.op == Op::Tst || before.op == Op::Teq) {
        const char sign = before.op == Op::Tst ? '&' : '^';
        return cond == Eq || cond == Ne ? fmt::format("({} {} {}) {} 0u", a, sign, b, is) : fmt::format("int32_t({} {} {}) {} 0", a, sign, b, is);
    }
    if (before.op == Op::Cmp) {
        if (cond == Mi || cond == Pl) return fmt::format("int32_t({} - {}) {} 0", a, b, is);
        if (cond >= Ge) return fmt::format("int32_t({}) {} int32_t({})", a, is, b);
        if (before.has_imm && before.imm == 0 && (cond == Cs || cond == Cc)) return cond == Cs ? "true" : "false";      // no unsigned number is below 0
        return fmt::format("{} {} {}", a, is, b);
    }
    // cmn: the sum. Unsigned conditions ask for the carry out of it, signed ones for the sum as it is without the limit of 32 bits.
    switch (cond) {
        case Eq: case Ne: return fmt::format("uint32_t({} + {}) {} 0u", a, b, is);
        case Mi: case Pl: return fmt::format("int32_t({} + {}) {} 0", a, b, is);
        case Cs: case Cc: return fmt::format("uint64_t({}) + {} {} 0x100000000u", a, b, cond == Cs ? ">=" : "<");
        case Hi: return fmt::format("uint64_t({}) + {} > 0x100000000u", a, b);                                         // a carry, and something beside it
        case Ls: return fmt::format("uint64_t({}) + {} <= 0x100000000u", a, b);
        default: return fmt::format("int64_t(int32_t({})) + int32_t({}) {} 0", a, b, is);
    }
}

}  // namespace nue::legacy::arm::tool::a32
