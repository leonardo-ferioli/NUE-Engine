// The first program: it gets numbers through its mailbox, how many first, and gives their sum back, in its other mailbox and in memory.
#include "nue_legacy/cell_spu/host.hpp"
#include "spu_asm.hpp"

#include <fstream>

int main(int argc, char** argv) {
    using namespace nue::legacy::cell_spu;
    using namespace nue::legacy::cell_spu::test;
    if (argc != 2) return 2;
    Assembler a(0x100);
    const Label again = a.label(), done = a.label(), result = a.label();
    a.i(Op::il, 3, 0);
    a.i(Op::rdch, 4, RdInMbox);
    a.bind(again);
    a.to(Op::brz, 4, done);
    a.i(Op::rdch, 5, RdInMbox);
    a.i(Op::a, 3, 3, 5);
    a.i(Op::ai, 4, 4, -1);
    a.to(Op::br, again);
    a.bind(done);
    a.to(Op::stqr, 3, result);
    a.i(Op::wrch, WrOutMbox, 3);
    a.stop(0x102);
    a.skip_to(0x140);
    a.bind(result);
    a.quad(0, 0, 0, 0);
    const std::vector<uint8_t> file = a.elf(0x100, "first");
    std::ofstream out(std::string(argv[1]) + "/guest.elf", std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    return out.good() ? 0 : 1;
}
