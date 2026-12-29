// A program that finds out itself where it lies, as SPURS jobs are: a raw image without an address. It loads from the program counter on, makes the address of a function from it, and
// has a switch whose table holds distances.
#include "nue_legacy/cell_spu/host.hpp"
#include "spu_asm.hpp"

#include <fstream>

int main(int argc, char** argv) {
    using namespace nue::legacy::cell_spu;
    using namespace nue::legacy::cell_spu::test;
    if (argc != 2) return 2;
    Assembler a(0);
    const Label f = a.label(), g = a.label(), loop = a.label(), here = a.label(), done = a.label(), number = a.label(), result = a.label();
    a.i(Op::il, 10, 0), a.i(Op::il, 11, 0);
    a.i(Op::brsl, 2, 4);
    const uint32_t from = a.here();                                 // $2 is this place
    constexpr uint32_t kG = 0x100;
    a.bind(loop);
    a.to(Op::brsl, 13, here);
    a.bind(here);
    a.i(Op::ai, 13, 13, 7 * 4);
    a.i(Op::shli, 14, 11, 2);
    a.i(Op::a, 15, 13, 14);
    a.i(Op::lqx, 16, 13, 14);
    a.i(Op::rotqby, 16, 16, 15);
    a.i(Op::a, 16, 16, 13);
    a.i(Op::bi, 16);
    for (uint32_t n = 0; n < 3; ++n) a.word(12 + n * 12);           // the table: three words, and the cases of three instructions behind it
    for (int32_t n = 0; n < 3; ++n) a.i(Op::shli, 10, 10, 3), a.i(Op::ai, 10, 10, n + 1), a.to(Op::br, done);
    a.bind(done);
    a.i(Op::ai, 11, 11, 1);
    a.i(Op::ceqi, 12, 11, 3);
    a.to(Op::brz, 12, loop);
    a.to(Op::lqr, 20, number);
    a.i(Op::a, 10, 10, 20);
    a.i(Op::ai, 5, 2, int32_t(kG - from));
    a.call(f);
    a.i(Op::bisl, 0, 5);
    a.to(Op::stqr, 10, result);
    a.i(Op::wrch, WrOutMbox, 2);
    a.i(Op::rdch, 21, RdInMbox);
    a.i(Op::a, 10, 10, 21);
    a.stop(0x101);
    a.i(Op::a, 10, 10, 10);
    a.stop(0x100);
    a.skip_to(kG);
    a.bind(g);
    a.i(Op::stqd, 0, 16, 1), a.i(Op::stqd, 1, -32, 1), a.i(Op::ai, 1, 1, -32);
    a.i(Op::ai, 10, 10, 5);
    a.call(f);
    a.i(Op::ai, 1, 1, 32), a.i(Op::lqd, 0, 16, 1);
    a.back();
    a.bind(f);
    a.i(Op::shli, 10, 10, 1);
    a.back();
    a.align(16);
    a.bind(number);
    a.quad(1000, 0, 0, 0);
    a.bind(result);
    a.quad(0, 0, 0, 0);
    const std::vector<uint8_t> bytes = a.bytes();
    std::ofstream out(std::string(argv[1]) + "/guest.bin", std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    return out.good() ? 0 : 1;
}
