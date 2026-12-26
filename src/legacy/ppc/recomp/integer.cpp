// Owner: package ppc-integer. Results are computed on 64 bits; on the 750 family only the low word counts, and everything that reads a whole register reads its low
// word (emitter.hpp, record). Here are the instructions the first test guest uses; the others come from src/legacy/x360/recomp/recompiler.cpp.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {

bool emit_integer(Emitter& e) {
    const Insn& i = e.i;
    const bool overflow = (info(i.op).modifiers & kOe) && i.overflow();
    switch (i.op) {
        case Op::addi:
            if (i.ra() == 0) e.line("{}.s64 = {};", e.r(i.rd()), e.immediate());
            else e.line("{}.s64 = {}.s64 + {};", e.r(i.rd()), e.r(i.ra()), e.immediate());
            return true;
        case Op::addis:
            if (i.ra() == 0) e.line("{}.s64 = int32_t({}) * 65536;", e.r(i.rd()), e.immediate());
            else e.line("{}.s64 = {}.s64 + int32_t({}) * 65536;", e.r(i.rd()), e.r(i.ra()), e.immediate());
            return true;
        case Op::add:
            if (overflow) return false;
            e.line("{}.u64 = {}.u64 + {}.u64;", e.r(i.rd()), e.r(i.ra()), e.r(i.rb()));
            if (i.record()) e.record(i.rd());
            return true;
        case Op::subf:
            if (overflow) return false;
            e.line("{}.u64 = {}.u64 - {}.u64;", e.r(i.rd()), e.r(i.rb()), e.r(i.ra()));
            if (i.record()) e.record(i.rd());
            return true;
        case Op::or_:
            if (i.rd() == i.rb()) e.line("{}.u64 = {}.u64;", e.r(i.ra()), e.r(i.rd()));
            else e.line("{}.u64 = {}.u64 | {}.u64;", e.r(i.ra()), e.r(i.rd()), e.r(i.rb()));
            if (i.record()) e.record(i.ra());
            return true;
        case Op::ori:
            if (i.word != 0x60000000) e.line("{}.u64 = {}.u64 | uint16_t({});", e.r(i.ra()), e.r(i.rd()), e.immediate());
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
