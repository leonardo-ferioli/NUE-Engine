// Owner: package ppc-integer.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {

bool emit_compare(Emitter& e) {
    const Insn& i = e.i;
    const char* bits = i.l() ? "64" : "32";
    switch (i.op) {
        case Op::cmp: e.line("{}.compare<int{}_t>({}.s{}, {}.s{}, {});", e.cr(i.crfd()), bits, e.r(i.ra()), bits, e.r(i.rb()), bits, e.xer()); return true;
        case Op::cmpl: e.line("{}.compare<uint{}_t>({}.u{}, {}.u{}, {});", e.cr(i.crfd()), bits, e.r(i.ra()), bits, e.r(i.rb()), bits, e.xer()); return true;
        case Op::cmpi: e.line("{}.compare<int{}_t>({}.s{}, {}, {});", e.cr(i.crfd()), bits, e.r(i.ra()), bits, i.simm(), e.xer()); return true;
        case Op::cmpli: e.line("{}.compare<uint{}_t>({}.u{}, {}, {});", e.cr(i.crfd()), bits, e.r(i.ra()), bits, i.uimm(), e.xer()); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
