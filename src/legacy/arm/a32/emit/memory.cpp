// Single loads and stores. What an address does that is no multiple of the size is the business of memory.h, which knows the architecture. The new base is written before
// the loaded value, which wins when both are the same register; a store reads its register before the base moves. ldrt and its relatives read and write as if the
// program ran in user mode: nothing here is protected, so they are loads and stores.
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
    if (i.op == Op::Pld) return true;                                                           // a hint to a cache that is not here
    if (i.op == Op::Swp || i.op == Op::Swpb) { w.line("c.r[{}] = {}(c.r[{}], c.r[{}]);", i.rd, i.op == Op::Swp ? "A32_SWP" : "A32_SWPB", i.rn, i.rm); return true; }
    if (!i.loads() && !i.stores()) return false;
    if (const std::string value = w.literal(i); !value.empty()) { w.line("c.r[{}] = {};", i.rd, value); return true; }

    const bool pair = i.op == Op::Ldrd || i.op == Op::Strd;
    if (!i.writeback && !pair) {
        if (i.loads()) w.line("c.r[{}] = {}({});", i.rd, macro(i.op), w.address(i));
        else w.line("{}({}, {});", macro(i.op), w.address(i), w.reg(i, i.rd, i.thumb ? 0 : 4));     // pc is stored as the instruction's address + 12
        return true;
    }
    w.line("const uint32_t a = {};", i.pre ? w.address(i) : w.base_register(i));
    if (i.writeback && !i.pre) w.line("const uint32_t next = {};", w.address(i));
    const char* const next = i.pre ? "a" : "next";
    if (i.loads()) {
        if (pair) w.line("const uint32_t v = A32_LD32(a), high = A32_LD32(a + 4);");
        else w.line("const uint32_t v = {}(a);", macro(i.op));
        if (i.writeback) w.line("c.r[{}] = {};", i.rn, next);
        w.line("c.r[{}] = v;", i.rd);
        if (pair) w.line("c.r[{}] = high;", i.rd2);
    } else {
        if (pair) {
            w.line("A32_ST32(a, c.r[{}]);", i.rd);
            w.line("A32_ST32(a + 4, c.r[{}]);", i.rd2);
        } else w.line("{}(a, {});", macro(i.op), w.reg(i, i.rd, i.thumb ? 0 : 4));
        if (i.writeback) w.line("c.r[{}] = {};", i.rn, next);
    }
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
