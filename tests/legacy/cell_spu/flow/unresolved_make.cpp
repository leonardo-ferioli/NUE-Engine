// What the tool calls a problem, one in each way that the program can go, and is told to translate all the same.
#include "nue_legacy/cell_spu/host.hpp"
#include "spu_asm.hpp"

#include <fstream>

int main(int argc, char** argv) {
    using namespace nue::legacy::cell_spu;
    using namespace nue::legacy::cell_spu::test;
    if (argc != 2) return 2;
    constexpr uint32_t kNoInstruction = 0x00800000;
    if (isa::decode(kNoInstruction).op != Op::illegal) return 2;
    Assembler a(0x100);
    const Label cases[6] = {a.label(), a.label(), a.label(), a.label(), a.label(), a.label()};
    a.i(Op::il, 10, 0);
    for (int32_t n = 0; n < 6; ++n) a.i(Op::ceqi, 4, 3, n), a.to(Op::brnz, 4, cases[n]);
    a.stop(0x100);
    a.bind(cases[0]);
    a.i(Op::ai, 10, 10, 1);
    a.word(kNoInstruction);
    a.bind(cases[1]);
    a.i(Op::ai, 10, 10, 2);
    a.i(Op::br, 0x1F000 - int32_t(a.here()));
    a.bind(cases[2]);
    a.i(Op::ai, 10, 10, 3);
    a.i(Op::rdch, 10, WrSRR0);
    a.stop(0x100);
    a.bind(cases[3]);
    a.i(Op::ai, 10, 10, 4);
    a.i(Op::wrch, RdSRR0, 10);
    a.stop(0x100);
    a.bind(cases[4]);
    a.i(Op::ai, 10, 10, 5);
    a.i(Op::brsl, 0, 0x1F004 - int32_t(a.here()));
    a.i(Op::ai, 10, 10, 6);
    a.stop(0x100);
    a.bind(cases[5]);
    a.i(Op::ai, 10, 10, 7);                                         // and nothing behind it
    const std::vector<uint8_t> file = a.elf(0x100, "unresolved");
    std::ofstream out(std::string(argv[1]) + "/guest.elf", std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    return out.good() ? 0 : 1;
}
