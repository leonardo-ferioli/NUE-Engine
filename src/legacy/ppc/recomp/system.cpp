// Owner: package ppc-integer.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {

bool emit_system(Emitter& e) {
    const Insn& i = e.i;
    switch (i.op) {
        case Op::mfspr:
            switch (i.spr()) {
                case 1: e.line("{}.u64 = {}.get();", e.r(i.rd()), e.xer()); return true;
                case 8: e.line("{}.u64 = ctx.lr;", e.r(i.rd())); return true;
                case 9: e.line("{}.u64 = {}.u64;", e.r(i.rd()), e.ctr()); return true;
                default: e.line("{}.u64 = PPC_MFSPR({});", e.r(i.rd()), i.spr()); return true;
            }
        case Op::mtspr:
            switch (i.spr()) {
                case 1: e.line("{}.set({}.u32);", e.xer(), e.r(i.rd())); return true;
                case 8: e.line("ctx.lr = {}.u64;", e.r(i.rd())); return true;
                case 9: e.line("{}.u64 = {}.u64;", e.ctr(), e.r(i.rd())); return true;
                default: e.line("PPC_MTSPR({}, {}.u32);", i.spr(), e.r(i.rd())); return true;
            }
        case Op::sc: e.line("PPC_SYSCALL();"); return true;
        case Op::isync: e.line("PPC_ISYNC();"); return true;
        case Op::sync: e.line("PPC_{}();", i.bits(9, 11) == 1 ? "LWSYNC" : "SYNC"); return true;
        case Op::eieio: e.line("PPC_EIEIO();"); return true;
        case Op::rfi: e.line("PPC_RFI();"); e.line("return;"); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
