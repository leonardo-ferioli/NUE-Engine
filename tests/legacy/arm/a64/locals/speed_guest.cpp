// Three long loops for the measurement of registers_as_locals and vectors_as_locals: integers, floats one by one, floats four at a time. speed.cpp has them in C++.
#include "a64_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>
#include <functional>

using namespace arm_test;
using namespace nue::legacy::arm;

static uint32_t three(uint32_t op, uint32_t d, uint32_t n, uint32_t m) { return op | m << 16 | n << 5 | d; }
static constexpr uint32_t kFmulS = 0x1E200800, kFaddS = 0x1E202800, kFmul4 = 0x6E20DC00, kFadd4 = 0x4E20D400;

// for (; x1; --x1) for (x5 = x0, x6 = count; x6; --x6) { inner }
static void loops(A64Asm& a, const std::string& name, uint32_t count, const std::function<void()>& inner) {
    a.label(name + "_pass");
    a.mov(5, 0);
    a.movz(6, count);
    a.label(name + "_inner");
    inner();
    a.subs(6, 6, 1);
    a.b_cond(name + "_inner", 1);
    a.subs(1, 1, 1);
    a.b_cond(name + "_pass", 1);
}

static Program program(const std::string& name) {
    A64Asm a;
    a.word(0);
    a.word(0x1000);
    a.label("integer");                                                     // 7 instructions for each of 256 words
    a.movz(2, 0);
    a.movz(7, 0);
    loops(a, "integer", 256, [&] {
        a.word(0xF8408400 | 5 << 5 | 3);                                    // ldr x3, [x5], #8
        a.word(three(0xCA000000, 2, 2, 3));                                 // eor x2, x2, x3
        a.add_lsl(2, 2, 2, 5);
        a.word(three(0xCA400000, 2, 2, 2) | 7 << 10);                       // eor x2, x2, x2, lsr #7
        a.add_reg(7, 7, 2);
    });
    a.add_reg(0, 2, 7);
    a.ret();
    a.label("floats");                                                      // 9 for each of 128 pairs
    a.word(0x1E2703E0);                                                     // fmov s0, wzr
    a.word(0x1E2703E4);
    loops(a, "floats", 128, [&] {
        a.word(0xBD400000 | 5 << 5 | 1);                                    // ldr s1, [x5]
        a.word(0xBD400400 | 5 << 5 | 2);                                    // ldr s2, [x5, #4]
        a.word(three(kFmulS, 3, 1, 2));
        a.word(three(kFaddS, 0, 0, 3));
        a.word(three(kFmulS, 5, 3, 1));
        a.word(three(kFaddS, 4, 4, 5));
        a.add(5, 5, 8);
    });
    a.word(three(kFaddS, 0, 0, 4));
    a.word(0x1E260000);                                                     // fmov w0, s0
    a.ret();
    a.label("vectors");                                                     // 8 for each of 32 pairs of vectors
    a.word(0x6F00E400);                                                     // movi v0.2d, #0
    a.word(0x6F00E404);
    loops(a, "vectors", 32, [&] {
        a.word(0x3CC10400 | 5 << 5 | 1);                                    // ldr q1, [x5], #16
        a.word(0x3CC10400 | 5 << 5 | 2);
        a.word(three(kFmul4, 3, 1, 2));
        a.word(three(kFadd4, 0, 0, 3));
        a.word(three(kFmul4, 5, 3, 1));
        a.word(three(kFadd4, 4, 4, 5));
    });
    a.word(three(kFadd4, 0, 0, 4));
    a.word(0x9E660000);                                                     // fmov x0, d0
    a.ret();

    Program p;
    p.name = name;
    p.isa = Isa::A64;
    p.relocatable = true;
    for (const char* f : {"integer", "floats", "vectors"}) p.functions.push_back({a.offset(f), 0, f, false});
    Segment s;
    s.name = ".text";
    s.execute = true;
    s.bytes = a.finish();
    s.size = 0x1000;
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::string error;
    for (const char* const name : {"loops", "loops_locals"})
        if (!save(program(name), std::filesystem::path(argv[1]) / name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    return 0;
}
