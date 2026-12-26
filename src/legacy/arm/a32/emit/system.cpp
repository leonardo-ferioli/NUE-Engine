#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {

bool emit_system(Writer& w, const Instr& i) {
    switch (i.op) {
        case Op::Nop: return true;
        case Op::Svc: w.line("A32_SVC(0x{:X}u, 0x{:X}u);", i.imm, i.end() | uint32_t(i.thumb)); return true;
        case Op::Bkpt: w.line("A32_UNDEFINED(0x{:X}u, 0x{:X}u);", i.pc, i.raw); return true;
        case Op::Mrs: w.line("c.r[{}] = {};", i.rd, i.saved ? "a32_saved_status(c)" : "a32_status(c)"); return true;
        case Op::Msr: {
            const std::string v = i.has_imm ? fmt::format("0x{:X}u", i.imm) : w.reg(i, i.rm);
            w.line("{}(c, {}, {});", i.saved ? "a32_set_saved_status" : "a32_set_status", v, i.fields);
            if (!i.saved && (i.fields & 1)) w.line("A32_POLL(0, 0x{:X}u);", i.end());               // an interrupt that waited may be due now
            return true;
        }
        case Op::Mrc:
            if (w.unit.program.isa == Isa::V6K && i.cp == 15 && i.op1 == 0 && i.crn == 13 && i.crm == 0 && i.op2 == 3) w.line("c.r[{}] = c.tls;", i.rd);
            else w.line("c.r[{}] = A32_MRC({}, {}, {}, {}, {});", i.rd, i.cp, i.op1, i.crn, i.crm, i.op2);
            return true;
        case Op::Mcr: w.line("A32_MCR({}, {}, {}, {}, {}, {});", i.cp, i.op1, i.crn, i.crm, i.op2, w.reg(i, i.rd)); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a32
