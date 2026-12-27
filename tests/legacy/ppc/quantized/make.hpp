// Writes the guest of the quantised loads and stores: a function for each form, with a name that run.cpp looks up. r4 and r5 are the address, f3 the value.
#pragma once
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline int write_quantized_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, 0x80003100);
    for (int gqr = 0; gqr < 8; ++gqr)
        for (int w = 0; w < 2; ++w) {
            const std::string which = " " + std::to_string(gqr) + " " + std::to_string(w);
            c.function("load" + which, {i(Op::psq_l, 3, 0, 4, w, gqr), blr()});
            c.function("store" + which, {i(Op::psq_st, 3, 0, 4, w, gqr), blr()});
        }
    // Every form of the address, through the GQR that is written out in place and through another.
    for (const int gqr : {0, 5})
        for (int w = 0; w < 2; ++w)
            for (const bool store : {false, true}) {
                const std::string end = std::string(store ? "st" : "l") + " " + std::to_string(gqr) + " " + std::to_string(w);
                const Op d = store ? Op::psq_st : Op::psq_l, du = store ? Op::psq_stu : Op::psq_lu, x = store ? Op::psq_stx : Op::psq_lx, ux = store ? Op::psq_stux : Op::psq_lux;
                for (const int offset : {-2048, -9, 2047}) c.function("offset " + std::to_string(offset) + " " + end, {i(d, 3, offset, 4, w, gqr), blr()});
                c.function("absolute " + end, {i(d, 3, 0x100, 0, w, gqr), blr()});
                c.function("update " + end, {i(du, 3, -20, 4, w, gqr), blr()});
                c.function("indexed " + end, {i(x, 3, 4, 5, w, gqr), blr()});
                c.function("indexed absolute " + end, {i(x, 3, 0, 5, w, gqr), blr()});
                c.function("indexed update " + end, {i(ux, 3, 4, 5, w, gqr), blr()});
            }
    // The guest writes the register itself: a system through SPR 912, a program of the Wii U through 896.
    for (int n = 0; n < 8; ++n) {
        const auto written = [&](const char* name, int spr) {
            c.function(name + std::to_string(n), {i(Op::mtspr, spr + n, 3), i(Op::psq_l, 3, 0, 4, 0, n), i(Op::psq_st, 3, 16, 4, 0, n), blr()});
        };
        written("written ", 912);
        if (tool::profile(cpu).user_gqr) written("written by the user ", 896);
    }
    c.function("vertex", {i(Op::psq_st, 1, 0, 4, 0, 0), i(Op::psq_st, 2, 0, 4, 1, 0), i(Op::psq_st, 3, 0, 4, 0, 5), i(Op::psq_st, 1, 0, 4, 1, 6), i(Op::psq_st, 2, 0, 4, 0, 6), blr()});
    c.function("dcbz_l", {i(Op::dcbz_l, 4, 5), blr()});
    std::string error;
    if (save(c.program(0x80003100), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
