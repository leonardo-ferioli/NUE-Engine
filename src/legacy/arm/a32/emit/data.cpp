#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {

bool emit_data(Writer& w, const Instr& i) {
    if (i.op == Op::Clz) { w.line("c.r[{}] = a32_clz({});", i.rd, w.reg(i, i.rm)); return true; }
    if (!i.data()) return false;
    const bool flags = i.s || i.compares();
    const uint32_t want = flags ? w.live : 0;
    std::string carry, before;
    const std::string b = w.operand(i, i.logical() && (want & kC), carry, before);
    const std::string a = i.rn < 0 ? "" : w.base_register(i);
    if (!before.empty()) w.line("{}", before);
    if (i.logical()) {
        std::string r;
        switch (i.op) {
            case Op::And: case Op::Tst: r = a + " & " + b; break;
            case Op::Eor: case Op::Teq: r = a + " ^ " + b; break;
            case Op::Orr: r = a + " | " + b; break;
            case Op::Bic: r = a + " & ~" + b; break;
            case Op::Mvn: r = "~" + b; break;
            default: r = b; break;
        }
        if (!want) { if (!i.compares()) w.line("c.r[{}] = {};", i.rd, r); return true; }
        w.line("const uint32_t r = {};", r);
        if ((want & kC) && !carry.empty()) w.line("c.c = {};", carry);                      // before the register is written: the shifter read it
        if (want & kN) w.line("c.n = r >> 31;");
        if (want & kZ) w.line("c.z = r == 0;");
        if (!i.compares()) w.line("c.r[{}] = r;", i.rd);
        return true;
    }
    std::string first = a, second = b, in = "0";
    if (i.op == Op::Rsb || i.op == Op::Rsc) std::swap(first, second);
    const bool subtract = i.op == Op::Sub || i.op == Op::Rsb || i.op == Op::Cmp || i.op == Op::Sbc || i.op == Op::Rsc;
    if (i.op == Op::Sub || i.op == Op::Rsb || i.op == Op::Cmp) in = "1";
    if (i.op == Op::Adc || i.op == Op::Sbc || i.op == Op::Rsc) in = "c.c";
    if (!want) {
        if (i.compares()) return true;
        if (i.target != kUnknown) w.line("c.r[{}] = 0x{:X}u;", i.rd, i.target);
        else if (in == "c.c") w.line("c.r[{}] = {} + {}{} + c.c;", i.rd, first, subtract ? "~" : "", second);
        else w.line("c.r[{}] = {} {} {};", i.rd, first, subtract ? "-" : "+", second);
        return true;
    }
    w.line("const A32Sum r = a32_add({}, {}{}, {});", first, subtract ? "~" : "", second, in);
    if (want & kN) w.line("c.n = r.value >> 31;");
    if (want & kZ) w.line("c.z = r.value == 0;");
    if (want & kC) w.line("c.c = r.carry;");
    if (want & kV) w.line("c.v = r.overflow;");
    if (!i.compares()) w.line("c.r[{}] = r.value;", i.rd);
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
