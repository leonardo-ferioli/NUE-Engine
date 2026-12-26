#include "a64/emit/writer.hpp"
#include "nue_legacy/arm/a64/context.h"

namespace nue::legacy::arm::tool::a64 {

bool emit_system(Writer& w, const Insn& i) {
    const uint32_t t = i.bits(4, 0), which = i.bits(20, 5);
    switch (i.op()) {
        case A64Op::NOP: case A64Op::HINT: case A64Op::YIELD: case A64Op::WFE: case A64Op::WFI: case A64Op::SEV: case A64Op::SEVL: return true;
        case A64Op::SVC: w.line("A64_SVC(0x{:X});", i.bits(20, 5)); return true;
        case A64Op::BRK: w.line("A64_STOP(Breakpoint, {}, 0x{:X});", w.image_address(i.offset), i.bits(20, 5)); return true;
        case A64Op::CLREX: w.line("c.exclusive_bytes = 0;"); return true;
        case A64Op::DMB: case A64Op::DSB: w.line("__atomic_thread_fence(__ATOMIC_SEQ_CST);"); return true;
        case A64Op::ISB: w.line("__atomic_signal_fence(__ATOMIC_SEQ_CST);"); return true;
        case A64Op::MRS:
            switch (which) {
                case kTpidrEl0: w.set(true, t, "c.tpidr"); break;
                case kTpidrroEl0: w.set(true, t, "c.tpidrro"); break;
                case kNzcv: w.set(true, t, "uint64_t(a64_flags(c)) << 28"); break;
                case kFpcr: w.set(true, t, "c.fpcr"); break;
                case kFpsr: w.set(true, t, "c.fpsr"); break;
                case kCntpctEl0: case kCntvctEl0: w.set(true, t, "A64_TICKS()"); break;
                default: w.set(true, t, fmt::format("A64_READ_REGISTER(0x{:X})", which)); break;
            }
            return true;
        case A64Op::MSR_reg:
            switch (which) {
                case kTpidrEl0: w.line("c.tpidr = {};", w.x(t)); break;
                case kNzcv: w.line("a64_set_flags(c, uint32_t({} >> 28) & 15);", w.x(t)); break;
                case kFpcr: w.line("a64_set_fpcr(c, {});", w.x(t)); break;
                case kFpsr: w.line("c.fpsr = {} & 0xF800009F;", w.x(t)); break;
                default: w.line("A64_WRITE_REGISTER(0x{:X}, {});", which, w.x(t)); break;
            }
            return true;
        case A64Op::DC_ZVA: w.line("for (uint64_t a = {} & ~uint64_t(63), end = a + 64; a != end; a += 8) A64_STORE64(a, 0);", w.x(t)); return true;
        case A64Op::DC_CVAC: case A64Op::DC_CVAU: case A64Op::DC_CVAP: case A64Op::DC_CIVAC: case A64Op::IC_IVAU: return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
