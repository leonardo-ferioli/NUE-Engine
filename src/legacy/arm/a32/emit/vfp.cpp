// VFPv2: each operation is one function of nue_legacy/arm/a32/vfp.h over registers of the context, which are c.s[0] to c.s[31] and at the same place c.d[0] to c.d[15]
// (c.sw and c.dw: their bits). c.fpscr is handed along for the flags and for the results that need a second look. VFP.md has the table.
//
// An operation whose destination is outside the first bank is a short vector when FPSCR says so, and only the running guest knows that: the text asks. Compilers never set
// LEN, but the mathematics library of the console's SDK does.
#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

std::string v(const char* file, int n) { return fmt::format("c.{}[{}]", file, n); }
std::string value(int n, bool wide) { return v(wide ? "d" : "s", n); }
std::string bits(int n, bool wide) { return v(wide ? "dw" : "sw", n); }
std::string word(int n) { return v("sw", n); }                                                  // a single register, or half of a double one: d2 is words 4 and 5
std::string r(int n) { return fmt::format("c.r[{}]", n); }

// A statement for one register, or the short vector.
void either(Writer& w, const Instr& i, const char* operation, const std::string& scalar) {
    if (i.vd < (i.wide ? 4 : 8)) { w.line("{}", scalar); return; }
    w.line("if (A32_VFP_LEN) a32_vfp_vector<A32Vfp::{}>(c.{}, {}, {}, {}, c.fpscr);", operation, i.wide ? "d" : "s", i.vd, i.vn < 0 ? i.vd : i.vn, i.vm);
    w.line("else {}", scalar);
}

bool arithmetic(Writer& w, const Instr& i) {
    const std::string d = value(i.vd, i.wide);
    const auto two = [&](const char* name, const char* operation) {
        either(w, i, operation, fmt::format("{} = a32_{}({}, {}, c.fpscr);", d, name, value(i.vn, i.wide), value(i.vm, i.wide)));
        return true;
    };
    const auto three = [&](const char* name, const char* operation) {
        either(w, i, operation, fmt::format("{0} = a32_{1}({0}, {2}, {3}, c.fpscr);", d, name, value(i.vn, i.wide), value(i.vm, i.wide)));
        return true;
    };
    const auto copy = [&](const char* operation, const char* change) {                          // of the bits: nothing is flushed or made quiet
        either(w, i, operation, fmt::format("{} = {}{};", bits(i.vd, i.wide), bits(i.vm, i.wide), change));
        return true;
    };
    switch (i.op) {
        case Op::Vmla: return three("vmla", "Mla");
        case Op::Vmls: return three("vmls", "Mls");
        case Op::Vnmla: return three("vnmla", "Nmla");
        case Op::Vnmls: return three("vnmls", "Nmls");
        case Op::Vmul: return two("vmul", "Mul");
        case Op::Vnmul: return two("vnmul", "Nmul");
        case Op::Vadd: return two("vadd", "Add");
        case Op::Vsub: return two("vsub", "Sub");
        case Op::Vdiv: return two("vdiv", "Div");
        case Op::Vsqrt: either(w, i, "Sqrt", fmt::format("{} = a32_vsqrt({}, c.fpscr);", d, value(i.vm, i.wide))); return true;
        case Op::Vmov: return copy("Mov", "");
        case Op::Vabs: return copy("Abs", i.wide ? " & 0x7FFFFFFFFFFFFFFFull" : " & 0x7FFFFFFFu");
        case Op::Vneg: return copy("Neg", i.wide ? " ^ 0x8000000000000000ull" : " ^ 0x80000000u");
        default: return false;
    }
}

// Never short vectors, whatever LEN says.
bool conversion(Writer& w, const Instr& i) {
    switch (i.op) {
        case Op::Vcmp: case Op::Vcmpe:
            w.line("a32_{}({}, {}, c.fpscr);", i.op == Op::Vcmp ? "vcmp" : "vcmpe", value(i.vd, i.wide), i.vm >= 0 ? value(i.vm, i.wide) : i.wide ? "0.0" : "0.0f");
            return true;
        case Op::VcvtFloat: w.line("{} = a32_{}({}, c.fpscr);", value(i.vd, !i.wide), i.wide ? "vcvt_f32" : "vcvt_f64", value(i.vm, i.wide)); return true;
        case Op::VcvtFromInt: w.line("{} = a32_vcvt_from_{}<{}>({}, c.fpscr);", value(i.vd, i.wide), i.x ? "s32" : "u32", i.wide ? "double" : "float", word(i.vm)); return true;
        case Op::VcvtToInt: w.line("{} = a32_{}_{}({}, c.fpscr);", word(i.vd), i.round ? "vcvtr" : "vcvt", i.x ? "s32" : "u32", value(i.vm, i.wide)); return true;
        default: return false;
    }
}

bool transfer(Writer& w, const Instr& i) {
    const auto half = [&] { return word(i.wide ? 2 * i.vn + int(i.x) : i.vn); };
    const int pair = i.wide ? 2 * i.vm : i.vm;
    switch (i.op) {
        case Op::VmovToCore: w.line("{} = {};", r(i.rd), half()); return true;
        case Op::VmovFromCore: w.line("{} = {};", half(), r(i.rd)); return true;
        case Op::VmovPairToCore:
            w.line("{} = {};", r(i.rd), word(pair));
            w.line("{} = {};", r(i.rd2), word(pair + 1));
            return true;
        case Op::VmovPairFromCore:
            if (i.wide) { w.line("{} = uint64_t({}) << 32 | {};", bits(i.vm, true), r(i.rd2), r(i.rd)); return true; }
            w.line("{} = {};", word(pair), r(i.rd));
            w.line("{} = {};", word(pair + 1), r(i.rd2));
            return true;
        case Op::Vmsr: w.line("A32_VMSR({});", r(i.rd)); return true;                           // the host's mode changes with it
        case Op::Vmrs:
            if (i.rd != 15) { w.line("{} = c.fpscr;", r(i.rd)); return true; }
            if (w.live & kN) w.line("c.n = c.fpscr >> 31;");                                    // what the last comparison said, as far as somebody reads it
            if (w.live & kZ) w.line("c.z = c.fpscr >> 30 & 1;");
            if (w.live & kC) w.line("c.c = c.fpscr >> 29 & 1;");
            if (w.live & kV) w.line("c.v = c.fpscr >> 28 & 1;");
            return true;
        default: return false;
    }
}

std::string at(uint32_t offset) { return offset ? fmt::format("a + {}", offset) : "a"; }
std::string both(const std::string& high, const std::string& low) { return fmt::format("uint64_t({}) << 32 | {}", high, low); }         // the low word is at the lower address

// What a literal load reads when nobody can change it, as for ldr: a number, or an address that the loader puts there.
std::string literal(Writer& w, const Instr& i, uint32_t offset) {
    if (i.op != Op::Vldr || i.target == kUnknown) return "";
    Instr one = i;
    one.op = Op::Ldr;
    one.target = i.target + offset;
    return w.literal(one);
}
bool memory(Writer& w, const Instr& i) {
    switch (i.op) {
        case Op::Vldr: {
            const std::string low = literal(w, i, 0), high = i.wide ? literal(w, i, 4) : "";
            if (!low.empty() && (!i.wide || !high.empty())) { w.line("{} = {};", bits(i.vd, i.wide), i.wide ? both(high, low) : low); return true; }
            if (!i.wide) { w.line("{} = A32_LD32({});", bits(i.vd, false), w.address(i)); return true; }
            w.line("const uint32_t a = {};", w.address(i));
            w.line("{} = {};", bits(i.vd, true), both("A32_LD32(a + 4)", "A32_LD32(a)"));
            return true;
        }
        case Op::Vstr:
            if (!i.wide) { w.line("A32_ST32({}, {});", w.address(i), bits(i.vd, false)); return true; }
            w.line("const uint32_t a = {};", w.address(i));
            w.line("A32_ST32(a, {});", word(2 * i.vd));
            w.line("A32_ST32(a + 4, {});", word(2 * i.vd + 1));
            return true;
        case Op::Vldm: case Op::Vstm: {
            w.line("const uint32_t a = {}{};", w.base_register(i), i.add ? "" : fmt::format(" - {}", i.imm));
            const uint32_t size = i.wide ? 8 : 4;
            for (uint32_t k = 0; k < i.count; ++k) {
                const int n = i.vd + int(k);
                if (i.op == Op::Vstm) {
                    w.line("A32_ST32({}, {});", at(k * size), word(i.wide ? 2 * n : n));
                    if (i.wide) w.line("A32_ST32({}, {});", at(k * size + 4), word(2 * n + 1));
                } else if (i.wide) w.line("{} = {};", bits(n, true), both(fmt::format("A32_LD32({})", at(k * size + 4)), fmt::format("A32_LD32({})", at(k * size))));
                else w.line("{} = A32_LD32({});", bits(n, false), at(k * size));
            }
            if (i.writeback) w.line("{} = a{};", r(i.rn), i.add ? fmt::format(" + {}", i.imm) : "");
            return true;
        }
        default: return false;
    }
}

}  // namespace

bool emit_vfp(Writer& w, const Instr& i) { return arithmetic(w, i) || conversion(w, i) || transfer(w, i) || memory(w, i); }

}  // namespace nue::legacy::arm::tool::a32
