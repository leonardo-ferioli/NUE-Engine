#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {
const char* macro(Op op) {
    switch (op) {
        case Op::Ldr: return "A32_LDR";
        case Op::Ldrb: return "A32_LDRB";
        case Op::Ldrsb: return "A32_LDRSB";
        case Op::Ldrh: return "A32_LDRH";
        case Op::Ldrsh: return "A32_LDRSH";
        case Op::Str: return "A32_STR";
        case Op::Strb: return "A32_STRB";
        case Op::Strh: return "A32_STRH";
        default: return "";
    }
}
}  // namespace

bool emit_memory(Writer& w, const Instr& i) {
    if (i.op == Op::Pld) return true;
    if (i.op == Op::Swp || i.op == Op::Swpb) { w.line("c.r[{}] = {}(c.r[{}], c.r[{}]);", i.rd, i.op == Op::Swp ? "A32_SWP" : "A32_SWPB", i.rn, i.rm); return true; }
    if (!i.loads() && !i.stores()) return false;
    if (i.op == Op::Ldr && i.target != kUnknown && w.image.constant(i.target, 4)) {               // a literal
        w.line("c.r[{}] = 0x{:X}u;", i.rd, w.image.read(i.target, 4));
        return true;
    }
    w.line("const uint32_t a = {};", i.pre ? w.address(i) : w.base_register(i));
    if (i.writeback && !i.pre) w.line("const uint32_t next = {};", w.address(i));
    const char* const next = i.pre ? "a" : "next";
    if (i.op == Op::Ldrd) {
        w.line("const uint32_t low = A32_LD32(a), high = A32_LD32(a + 4);");
        if (i.writeback) w.line("c.r[{}] = {};", i.rn, next);
        w.line("c.r[{}] = low; c.r[{}] = high;", i.rd, i.rd2);
    } else if (i.op == Op::Strd) {
        w.line("A32_ST32(a, c.r[{}]); A32_ST32(a + 4, c.r[{}]);", i.rd, i.rd2);
        if (i.writeback) w.line("c.r[{}] = {};", i.rn, next);
    } else if (i.loads()) {
        w.line("const uint32_t v = {}(a);", macro(i.op));
        if (i.writeback) w.line("c.r[{}] = {};", i.rn, next);                                   // the loaded value wins over the new base
        w.line("c.r[{}] = v;", i.rd);
    } else {
        w.line("{}(a, {});", macro(i.op), w.reg(i, i.rd, i.thumb ? 0 : 4));
        if (i.writeback) w.line("c.r[{}] = {};", i.rn, next);
    }
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
