// Writes the guest of the floating-point tests: one function for each instruction of list.hpp, and a few that need more than one.
#pragma once
#include "float/list.hpp"
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline int write_float_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, kFloatCode);
    for (const uint32_t word : FloatWords(cpu).words) c.function("", {raw(word), blr()});
    // f3 to f6 = f1 / f2 in each of the four modes. To a compiler that knows nothing of the modes it is one division.
    c.function("four_divisions", {i(Op::mtfsfi, 7, 0), i(Op::fdiv, 3, 1, 2), i(Op::mtfsfi, 7, 1), i(Op::fdiv, 4, 1, 2), i(Op::mtfsfi, 7, 2), i(Op::fdiv, 5, 1, 2),
                                  i(Op::mtfsfi, 7, 3), i(Op::fdiv, 6, 1, 2), i(Op::mtfsfi, 7, 0), blr()});
    c.function("copy_single", {i(Op::lfs, 3, 0, 4), i(Op::stfs, 3, 4, 4), blr()});
    c.function("store_single", {i(Op::stfs, 1, 4, 4), blr()});
    c.function("fres", {i(Op::fres, 3, 1), blr()});
    c.function("frsqrte", {i(Op::frsqrte, 3, 1), blr()});
    // A thread switch as the systems write it: FPSCR goes to memory and comes back with everything in it.
    c.function("save_status", {i(Op::mffs, 0), i(Op::stfd, 0, 8, 4), blr()});
    c.function("load_status", {i(Op::lfd, 0, 8, 4), i(Op::mtfsf, 255, 0), blr()});
    std::string error;
    if (save(c.program(kFloatCode), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
