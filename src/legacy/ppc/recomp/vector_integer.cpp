// Vector instructions on integers and bits: add, subtract, compare, average, shift, multiply, sums across elements, logic. Owner: package ppc-altivec.
#include "recomp/vector_pairs.hpp"
#include "recomp/vector_text.hpp"

namespace nue::legacy::ppc::tool {
namespace {

// What only names a register, or makes one 0, is written as that: neither reads an operand whose value does not matter.
void logic(Emitter& e) {
    const Insn& i = e.i;
    if (i.op == Op::vor && emit_joined_load(e)) return;                 // the two parts of an unaligned load
    if (i.ra() != i.rb() || (i.op != Op::vor && i.op != Op::vxor)) return vector_call(e);
    if (i.op == Op::vxor) e.line("{} = PPCVRegister{{}};", e.v(i.rd()));
    else if (i.rd() != i.ra()) e.line("{} = {};", e.v(i.rd()), e.v(i.ra()));
}
}  // namespace

bool emit_vector_integer(Emitter& e) {
    switch (e.i.op) {
        case Op::vand: case Op::vandc: case Op::vnor: case Op::vor: case Op::vxor: case Op::vsel:
            logic(e);
            return true;

        case Op::vaddubm: case Op::vadduhm: case Op::vadduwm: case Op::vaddcuw: case Op::vsububm: case Op::vsubuhm: case Op::vsubuwm: case Op::vsubcuw:
        case Op::vavgub: case Op::vavguh: case Op::vavguw: case Op::vavgsb: case Op::vavgsh: case Op::vavgsw:
        case Op::vmaxub: case Op::vmaxuh: case Op::vmaxuw: case Op::vmaxsb: case Op::vmaxsh: case Op::vmaxsw:
        case Op::vminub: case Op::vminuh: case Op::vminuw: case Op::vminsb: case Op::vminsh: case Op::vminsw:
        case Op::vslb: case Op::vslh: case Op::vslw: case Op::vsrb: case Op::vsrh: case Op::vsrw: case Op::vsrab: case Op::vsrah: case Op::vsraw:
        case Op::vrlb: case Op::vrlh: case Op::vrlw:
        case Op::vmuleub: case Op::vmuleuh: case Op::vmulesb: case Op::vmulesh: case Op::vmuloub: case Op::vmulouh: case Op::vmulosb: case Op::vmulosh:
        case Op::vmladduhm: case Op::vmsumubm: case Op::vmsummbm: case Op::vmsumuhm: case Op::vmsumshm:
            vector_call(e);
            return true;

        case Op::vaddubs: case Op::vadduhs: case Op::vadduws: case Op::vaddsbs: case Op::vaddshs: case Op::vaddsws:
        case Op::vsububs: case Op::vsubuhs: case Op::vsubuws: case Op::vsubsbs: case Op::vsubshs: case Op::vsubsws:
        case Op::vmhaddshs: case Op::vmhraddshs: case Op::vmsumuhs: case Op::vmsumshs:
        case Op::vsum4ubs: case Op::vsum4sbs: case Op::vsum4shs: case Op::vsum2sws: case Op::vsumsws:
            vector_saturate(e);
            return true;

        case Op::vcmpequb: case Op::vcmpequh: case Op::vcmpequw: case Op::vcmpgtub: case Op::vcmpgtuh: case Op::vcmpgtuw: case Op::vcmpgtsb: case Op::vcmpgtsh: case Op::vcmpgtsw:
            vector_compare(e);
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
