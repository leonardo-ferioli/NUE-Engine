#include "emit/flow_cost.hpp"

namespace nue::legacy::mips::recomp {

namespace {
struct Row { Profile profile; uint8_t multiply, divide, multiply64, divide64; };
constexpr Row kRows[] = {
    {Profile::r3000a, 9, 36, 0, 0},                // multiplication takes 6, 9 or 13 with the size of the first operand
    {Profile::iop, 9, 36, 0, 0},
    {Profile::vr4300, 5, 37, 8, 69},               // as ares counts them (ares/n64/cpu/interpreter-ipu.cpp)
    {Profile::r5900, 4, 37, 0, 0},
    {Profile::allegrex, 5, 36, 0, 0},              // a guess after the others: no source for this processor
};
}  // namespace

unsigned cycles(const Instruction& i) {
    if (!i.valid) return 1;
    enum { one, multiply, divide, multiply64, divide64 } kind = one;
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_mult: case RABBITIZER_INSTR_ID_cpu_multu:
    case RABBITIZER_INSTR_ID_r5900_mult: case RABBITIZER_INSTR_ID_r5900_mult1: case RABBITIZER_INSTR_ID_r5900_multu1:
    case RABBITIZER_INSTR_ID_r5900_madd: case RABBITIZER_INSTR_ID_r5900_maddu: case RABBITIZER_INSTR_ID_r5900_madd1: case RABBITIZER_INSTR_ID_r5900_maddu1:
    case RABBITIZER_INSTR_ID_r4000allegrex_madd: case RABBITIZER_INSTR_ID_r4000allegrex_maddu: case RABBITIZER_INSTR_ID_r4000allegrex_msub: case RABBITIZER_INSTR_ID_r4000allegrex_msubu:
        kind = multiply;
        break;
    case RABBITIZER_INSTR_ID_cpu_div: case RABBITIZER_INSTR_ID_cpu_divu: case RABBITIZER_INSTR_ID_r5900_div1: case RABBITIZER_INSTR_ID_r5900_divu1: kind = divide; break;
    case RABBITIZER_INSTR_ID_cpu_dmult: case RABBITIZER_INSTR_ID_cpu_dmultu: kind = multiply64; break;
    case RABBITIZER_INSTR_ID_cpu_ddiv: case RABBITIZER_INSTR_ID_cpu_ddivu: kind = divide64; break;
    default: return 1;
    }
    for (const Row& r : kRows) if (r.profile == i.profile) {
        const unsigned cost = kind == multiply ? r.multiply : kind == divide ? r.divide : kind == multiply64 ? r.multiply64 : r.divide64;
        return cost ? cost : 1;
    }
    return 1;
}

}  // namespace nue::legacy::mips::recomp
