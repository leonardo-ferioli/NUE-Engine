// System calls, stops, hints, barriers, system registers, cache maintenance: what a program without privileges may write.
#include "a64/emit/writer.hpp"
#include "nue_legacy/arm/a64/context.h"

namespace nue::legacy::arm::tool::a64 {
namespace {

std::string read(uint32_t which) {
    switch (which) {
        case kTpidrEl0: return "c.tpidr";
        case kTpidrroEl0: return "c.tpidrro";
        case kNzcv: return "uint64_t(a64_flags(c)) << 28";
        case kFpcr: return "c.fpcr";
        case kFpsr: return "c.fpsr";
        case kCntpctEl0: case kCntvctEl0: return "A64_TICKS()";
        case kCtrEl0: return "A64_CTR_EL0";
        case kDczidEl0: return "A64_DCZID_EL0";
        default: return fmt::format("A64_READ_REGISTER(0x{:X})", which);                          // cntfrq_el0 among them: the console says how fast its clock is
    }
}
void write(Writer& w, uint32_t which, const std::string& value) {
    switch (which) {
        case kTpidrEl0: w.line("c.tpidr = {};", value); break;
        case kNzcv: w.line("a64_set_flags(c, uint32_t({} >> 28) & 15);", value); break;
        case kFpcr: w.line("a64_set_fpcr(c, {});", value); break;                                 // changes the host's mode too
        case kFpsr: w.line("c.fpsr = {} & 0xF800009F;", value); break;
        default: w.line("A64_WRITE_REGISTER(0x{:X}, {});", which, value); break;
    }
}

}  // namespace

bool emit_system(Writer& w, const Insn& i) {
    const uint32_t t = i.bits(4, 0);
    switch (i.op()) {
        case A64Op::NOP: case A64Op::HINT: case A64Op::SEV: case A64Op::SEVL: return true;        // sev: who waits in wfe looks again by itself
        case A64Op::YIELD: case A64Op::WFE: case A64Op::WFI:                                      // the thread waits for another one: let it run
            w.line("A64_SPIN({});", w.image_address(i.offset));
            w.forget();
            return true;
        case A64Op::SVC:
            w.line("A64_SVC(0x{:X});", i.bits(20, 5));
            w.forget();
            return true;
        case A64Op::BRK: w.line("A64_STOP(Breakpoint, {}, 0x{:X});", w.image_address(i.offset), i.bits(20, 5)); return true;
        case A64Op::CLREX: w.line("c.exclusive_bytes = 0;"); return true;

        case A64Op::DMB: case A64Op::DSB: {                                                       // the low bits of the option: 1 loads before everything, 2 stores before stores, 3 everything
            const uint32_t what = i.bits(9, 8);
            w.line("__atomic_thread_fence({});", what == 1 ? "__ATOMIC_ACQUIRE" : what == 2 ? "__ATOMIC_RELEASE" : "__ATOMIC_SEQ_CST");
            return true;
        }
        case A64Op::ISB: w.line("__atomic_signal_fence(__ATOMIC_SEQ_CST);"); return true;

        case A64Op::MRS: w.set(true, t, read(i.bits(20, 5))); return true;
        case A64Op::MSR_reg: write(w, i.bits(20, 5), w.x(t)); return true;

        case A64Op::DC_ZVA: w.line("for (uint64_t a = {} & ~uint64_t(63), end = a + 64; a != end; a += 16) A64_STORE128(a, 0);", w.x(t)); return true;
        case A64Op::DC_CVAC: case A64Op::DC_CVAU: case A64Op::DC_CVAP: case A64Op::DC_CIVAC: case A64Op::IC_IVAU: return true;     // the host's caches agree by themselves
        case A64Op::DC_IVAC: case A64Op::DC_ISW: case A64Op::DC_CSW: case A64Op::DC_CISW: case A64Op::IC_IALLU: case A64Op::IC_IALLUIS:
            w.unit.note("{}: {} at {:X} is for the kernel: it stops the guest", w.function.name, i.row->name, i.offset);
            w.line("A64_STOP(Undefined, {}, 0x{:X}u);", w.image_address(i.offset), i.word);
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
