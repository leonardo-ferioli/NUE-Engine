// The status register, coprocessors and system calls. All of it is the console's to answer (A32Host); modes and banks are the run time's (run/a32/modes.cpp).
#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {

bool emit_system(Writer& w, const Instr& i) {
    const uint32_t next = i.end() | uint32_t(i.thumb);
    switch (i.op) {
        case Op::Nop: return true;
        case Op::Svc: w.line("A32_SVC(0x{:X}u, {});", i.imm, w.place(next)); return true;
        case Op::Mrs: w.line("c.r[{}] = {};", i.rd, i.saved ? "a32_saved_status(c)" : "a32_status(c)"); return true;
        case Op::Msr: {
            const std::string v = i.has_imm ? fmt::format("0x{:X}u", i.imm) : w.reg(i, i.rm);
            w.line("{}(c, {}, {});", i.saved ? "a32_set_saved_status" : "a32_set_status", v, i.fields);
            if (!i.saved && (i.fields & 1)) w.line("A32_POLL(0, {});", w.place(next));              // an interrupt that waited may be due now
            return true;
        }
        case Op::Mrc:
            if (i.rd == 15) w.line("a32_set_nzcv(c, A32_MRC({}, {}, {}, {}, {}));", i.cp, i.op1, i.crn, i.crm, i.op2);
            else if (w.unit.program.isa == Isa::V6K && i.cp == 15 && i.op1 == 0 && i.crn == 13 && i.crm == 0 && i.op2 == 3) w.line("c.r[{}] = c.tls;", i.rd);
            else w.line("c.r[{}] = A32_MRC({}, {}, {}, {}, {});", i.rd, i.cp, i.op1, i.crn, i.crm, i.op2);
            return true;
        case Op::Mcr:
            w.line("A32_MCR({}, {}, {}, {}, {}, {});", i.cp, i.op1, i.crn, i.crm, i.op2, w.reg(i, i.rd));
            // Waiting for an interrupt is one of these on the Nintendo DS, and it begins here. On the ARM11 they are barriers, too many to look up each time.
            if (w.unit.options.safe_points != SafePoints::None && w.unit.program.isa != Isa::V6K) w.line("A32_POLL(0, {});", w.place(next));
            return true;
        // A breakpoint, and the coprocessor instructions that no coprocessor of these consoles knows: the processor takes its undefined exception there.
        case Op::Bkpt: case Op::Cdp: case Op::Ldc: case Op::Stc: case Op::Mrrc: case Op::Mcrr: w.line("A32_UNDEFINED(0x{:X}u, 0x{:X}u);", i.pc, i.raw); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a32
