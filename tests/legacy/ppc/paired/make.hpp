// Writes the guest of the paired-single tests: one function for each instruction of list.hpp, and a few that need more than one.
#pragma once
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"
#include "paired/list.hpp"

#include <cstdio>

inline int write_paired_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, kPairedCode);
    for (const uint32_t word : paired_words()) c.function("", {raw(word), blr()});
    // What a scalar instruction leaves in the second half: ps_merge11 brings it to the first, where stfs can see it.
    c.function("lfs_fill", {i(Op::lfs, 3, 0, 4), i(Op::ps_merge11, 3, 3, 3), i(Op::stfs, 3, 4, 4), blr()});
    c.function("fadds_fill", {i(Op::fadds, 3, 1, 2), i(Op::ps_merge11, 3, 3, 3), blr()});
    c.function("lfd_keeps", {i(Op::lfd, 3, 0, 4), blr()});
    c.function("fmr_keeps", {i(Op::fmr, 3, 1), blr()});
    c.function("dcbz_l", {i(Op::dcbz_l, 4, 5), blr()});
    c.function("dcbz_l_0", {i(Op::dcbz_l, 0, 5), blr()});
    // f10 to f17 = the 4 by 4 matrix in f1 to f8, two halves to a register, times the one in f20 to f27, as a mathematics library writes it.
    std::vector<Word> product;
    for (int row = 0; row < 4; ++row)
        for (int half = 0; half < 2; ++half) {
            const int to = 10 + 2 * row + half, left = 1 + 2 * row, right = 20 + half;
            product.push_back(i(Op::ps_muls0, to, right, left));
            product.push_back(i(Op::ps_madds1, to, right + 2, left, to));
            product.push_back(i(Op::ps_madds0, to, right + 4, left + 1, to));
            product.push_back(i(Op::ps_madds1, to, right + 6, left + 1, to));
        }
    product.push_back(blr());
    c.function("matrix", product);
    // f3 and f4 = the pair f1 * f2 rounded up and rounded down. To a compiler that knows nothing of the modes it is one product.
    c.function("two_modes", {i(Op::mtfsfi, 7, 2), i(Op::ps_mul, 3, 1, 2), i(Op::mtfsfi, 7, 3), i(Op::ps_mul, 4, 1, 2), i(Op::mtfsfi, 7, 0), blr()});
    std::string error;
    if (save(c.program(kPairedCode), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
