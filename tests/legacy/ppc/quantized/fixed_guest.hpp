// The guest of fixed.hpp, as an instruction list.
#pragma once
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"
#include "quantized/fixed.hpp"

namespace nue::legacy::ppc::test {

inline Program fixed_program(const std::string& name) {
    Code c(Cpu::Gekko, kFixedCode);
    for (int gqr = 0; gqr < 8; ++gqr)
        for (int w = 0; w < 2; ++w) {
            const std::string which = std::to_string(gqr) + " " + std::to_string(w);
            c.function("load " + which, {i(Op::psq_l, 3, 0, 4, w, gqr), blr()});
            c.function("store " + which, {i(Op::psq_st, 3, 0, 4, w, gqr), blr()});
            c.function("walk " + which, {i(Op::psq_lu, 3, 8, 4, w, gqr), i(Op::psq_stux, 3, 5, 6, w, gqr), blr()});
            c.function("pipe " + which, {i(Op::psq_st, 3, -0x800, 4, w, gqr), blr()});                       // r4 is 0xCC008800
        }
    c.function("write", {i(Op::mtspr, 913, 3), i(Op::mtspr, 918, 7), blr()});
    // A list of points in s16 (GQR5) times a matrix of floats, to floats (GQR0) and, as colours, to u8 (GQR2): r3 the matrix, r4 the points, r5 the result, r6 how many.
    std::vector<Word> transform = {mtctr(6), i(Op::psq_l, 1, 0, 3, 0, 0), i(Op::psq_l, 2, 8, 3, 0, 0), i(Op::psq_l, 3, 16, 3, 0, 0), i(Op::psq_l, 4, 24, 3, 0, 0), i(Op::addi, 5, 5, -16)};
    const std::vector<Word> loop = {i(Op::psq_l, 5, 0, 4, 0, 5), i(Op::psq_l, 6, 4, 4, 1, 5), i(Op::ps_mul, 7, 1, 5), i(Op::ps_madd, 7, 2, 6, 7), i(Op::ps_mul, 8, 3, 5), i(Op::ps_madd, 8, 4, 6, 8),
                                    i(Op::ps_sum0, 7, 7, 7, 7), i(Op::ps_sum0, 8, 8, 8, 8), i(Op::ps_merge00, 9, 7, 8), i(Op::psq_stu, 9, 16, 5, 0, 0), i(Op::psq_st, 9, 8, 5, 0, 2),
                                    i(Op::psq_st, 8, 10, 5, 1, 2), i(Op::addi, 4, 4, 6)};
    transform.insert(transform.end(), loop.begin(), loop.end());
    transform.push_back(bdnz(-int(loop.size())));
    transform.push_back(blr());
    c.function("transform", transform);
    Program p = c.program(kFixedCode);
    p.name = name;
    return p;
}

}  // namespace nue::legacy::ppc::test
