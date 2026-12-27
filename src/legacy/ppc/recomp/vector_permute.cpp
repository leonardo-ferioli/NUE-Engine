// Vector instructions that move elements: merge, splat, permute, shifts of the whole register, pack, unpack. Owner: package ppc-altivec.
#include "recomp/vector_text.hpp"

namespace nue::legacy::ppc::tool {

bool emit_vector_permute(Emitter& e) {
    switch (e.i.op) {
        case Op::vmrghb: case Op::vmrghh: case Op::vmrghw: case Op::vmrglb: case Op::vmrglh: case Op::vmrglw:
        case Op::vspltb: case Op::vsplth: case Op::vspltw: case Op::vspltisb: case Op::vspltish: case Op::vspltisw:
        case Op::vperm: case Op::vsldoi: case Op::vsl: case Op::vsr: case Op::vslo: case Op::vsro:
        case Op::vpkuhum: case Op::vpkuwum: case Op::vpkpx:
        case Op::vupkhsb: case Op::vupkhsh: case Op::vupkhpx: case Op::vupklsb: case Op::vupklsh: case Op::vupklpx:
            vector_call(e);
            return true;
        case Op::vpkuhus: case Op::vpkuwus: case Op::vpkshus: case Op::vpkswus: case Op::vpkshss: case Op::vpkswss:
            vector_saturate(e);
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
