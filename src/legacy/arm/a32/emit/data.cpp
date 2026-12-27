// The 16 data-processing instructions and clz. A subtraction is an addition of the complement, as in the processor, so that the carry means "no borrow". What writes pc is
// a jump, and branch.cpp asks for its value here.
#include "a32/emit/writer.hpp"

#include <utility>

namespace nue::legacy::arm::tool::a32 {
namespace {

std::string logic(Op op, const std::string& a, const std::string& b) {
    switch (op) {
        case Op::And: case Op::Tst: return a + " & " + b;
        case Op::Eor: case Op::Teq: return a + " ^ " + b;
        case Op::Orr: return a + " | " + b;
        case Op::Bic: return a + " & ~" + b;
        case Op::Mvn: return "~" + b;
        default: return b;
    }
}
struct Sum {                            // first + (~)second + in
    std::string first, second, in;
    bool subtracts = false;
    std::string text() const {          // the value alone
        if (in == "c.c") return subtracts ? fmt::format("{} + ~{} + c.c", first, second) : fmt::format("{} + {} + c.c", first, second);
        return fmt::format("{} {} {}", first, subtracts ? "-" : "+", second);
    }
};
Sum sum(Op op, std::string a, std::string b) {
    if (op == Op::Rsb || op == Op::Rsc) std::swap(a, b);
    const bool carry = op == Op::Adc || op == Op::Sbc || op == Op::Rsc, subtracts = carry ? op != Op::Adc : op == Op::Sub || op == Op::Rsb || op == Op::Cmp;
    return {std::move(a), std::move(b), carry ? "c.c" : subtracts ? "1" : "0", subtracts};
}

}  // namespace

std::string data_value(const Writer& w, const Instr& i) {
    if (i.target != kUnknown) return w.place(i.target);                 // relative to pc
    std::string carry, before;
    const std::string b = w.operand(i, false, carry, before), a = i.rn < 0 ? "" : w.base_register(i);
    return i.logical() ? logic(i.op, a, b) : sum(i.op, a, b).text();
}

// movs pc, lr and its relatives. In user and system mode there is no saved status register to take, and the ARM7TDMI sets the flags of the result there, as for any other
// register (recorded in SingleStepTests; the manual leaves it open). Of the other processors nothing is recorded, and there the flags stay.
std::string data_return(Writer& w, const Instr& i) {
    if (w.unit.program.isa != Isa::V4T) return data_value(w, i);
    std::string carry, before;
    const std::string b = w.operand(i, i.logical(), carry, before), a = i.rn < 0 ? "" : w.base_register(i);
    if (i.logical()) {
        if (!before.empty()) w.line("{}", before);
        w.line("const uint32_t r = {};", logic(i.op, a, b));
        w.line("if (!a32_has_saved_status(c)) {{ c.n = r >> 31; c.z = r == 0;{} }}", carry.empty() ? std::string() : fmt::format(" c.c = {};", carry));
        return "r";
    }
    const Sum s = sum(i.op, a, b);
    w.line("const A32Sum r = a32_add({}, {}{}, {});", s.first, s.subtracts ? "~" : "", s.second, s.in);
    w.line("if (!a32_has_saved_status(c)) {{ c.n = r.value >> 31; c.z = r.value == 0; c.c = r.carry; c.v = r.overflow; }}");
    return "r.value";
}

bool emit_data(Writer& w, const Instr& i) {
    if (i.op == Op::Clz) { w.line("c.r[{}] = a32_clz({});", i.rd, w.reg(i, i.rm)); return true; }
    if (!i.data()) return false;
    const uint32_t want = w.live & flags_written(i);
    if (!want) {
        if (!i.compares()) w.line("c.r[{}] = {};", i.rd, data_value(w, i));
        return true;                                                    // a comparison that nobody reads is nothing
    }
    std::string carry, before;
    const std::string b = w.operand(i, i.logical() && (want & kC), carry, before), a = i.rn < 0 ? "" : w.base_register(i);
    if (i.logical()) {
        if (!before.empty()) w.line("{}", before);
        w.line("const uint32_t r = {};", logic(i.op, a, b));
        if (want & kC) w.line("c.c = {};", carry);                      // before the register is written: the shifter read it
        if (want & kN) w.line("c.n = r >> 31;");
        if (want & kZ) w.line("c.z = r == 0;");
        if (!i.compares()) w.line("c.r[{}] = r;", i.rd);
        return true;
    }
    const Sum s = sum(i.op, a, b);
    if (!(want & (kC | kV))) {
        w.line("const uint32_t r = {};", s.text());
        if (want & kN) w.line("c.n = r >> 31;");
        if (want & kZ) w.line("c.z = r == 0;");
        if (!i.compares()) w.line("c.r[{}] = r;", i.rd);
        return true;
    }
    w.line("const A32Sum r = a32_add({}, {}{}, {});", s.first, s.subtracts ? "~" : "", s.second, s.in);
    if (want & kN) w.line("c.n = r.value >> 31;");
    if (want & kZ) w.line("c.z = r.value == 0;");
    if (want & kC) w.line("c.c = r.carry;");
    if (want & kV) w.line("c.v = r.overflow;");
    if (!i.compares()) w.line("c.r[{}] = r.value;", i.rd);
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
