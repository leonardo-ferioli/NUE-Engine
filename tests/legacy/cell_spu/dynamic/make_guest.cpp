// A program that brings a second one into its local store by DMA and calls it, as task managers do; and that changes one of its own instructions.
//
//   $3, bit 0    a third program comes to the same place in between, one that nobody has recompiled
//   $3, bit 1    `ai $12, $12, 1` becomes `ai $12, $12, 100`, and then itself again
#include "dynamic/places.hpp"
#include "nue_legacy/cell_spu/host.hpp"
#include "spu_asm.hpp"

#include <fstream>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
bool write(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    return out.good();
}

void main_program(Assembler& a) {
    const Label bring = a.label(), no_third = a.label(), no_patch = a.label(), changes = a.label(), change = a.label();
    const auto run_the_one_at = [&](uint32_t from) {
        a.i(Op::ila, 4, int32_t(from));
        a.call(bring);
        a.i(Op::ila, 6, int32_t(kPlace));
        a.i(Op::bisl, 0, 6);
    };
    a.move(80, 3);
    a.i(Op::il, 10, 1), a.i(Op::il, 12, 0);
    run_the_one_at(kSecond);
    a.i(Op::andi, 5, 80, 1);
    a.to(Op::brz, 5, no_third);
    run_the_one_at(kThird);
    run_the_one_at(kSecond);
    a.bind(no_third);
    a.call(changes);
    a.i(Op::andi, 5, 80, 2);
    a.to(Op::brz, 5, no_patch);
    a.load(21, *isa::encode(Op::ai, {12, 12, 100}));
    a.call(change);
    a.call(changes);
    a.load(21, *isa::encode(Op::ai, {12, 12, 1}));
    a.call(change);
    a.call(changes);
    a.bind(no_patch);
    a.i(Op::wrch, WrOutMbox, 10);
    a.i(Op::wrch, WrOutMbox, 12);
    a.stop(0x100);

    // The transfer, with the channels a program uses: 128 bytes from the address in $4 to kPlace, and then it waits for the tag.
    a.bind(bring);
    a.i(Op::ila, 7, int32_t(kPlace)), a.i(Op::wrch, MfcLsa, 7);
    a.i(Op::il, 7, 0), a.i(Op::wrch, MfcEah, 7);
    a.i(Op::wrch, MfcEal, 4);
    a.i(Op::il, 7, int32_t(kBytes)), a.i(Op::wrch, MfcSize, 7);
    a.i(Op::il, 7, int32_t(kTag)), a.i(Op::wrch, MfcTagId, 7);
    a.i(Op::il, 7, 0x40), a.i(Op::wrch, MfcCmd, 7);
    a.i(Op::il, 7, 1 << kTag), a.i(Op::wrch, WrTagMask, 7);
    a.i(Op::il, 7, 2), a.i(Op::wrch, WrTagUpdate, 7);
    a.i(Op::rdch, 8, RdTagStat);
    a.back();

    // The word in $21 over the first instruction of `changes`.
    a.bind(change);
    a.to(Op::lqr, 22, changes);
    a.i(Op::cwd, 23, 0, 1);
    a.i(Op::shufb, 24, 21, 22, 23);
    a.to(Op::stqr, 24, changes);
    a.i(Op::sync);
    a.back();
    a.align(16);
    a.bind(changes);
    a.i(Op::ai, 12, 12, 1);
    a.i(Op::shli, 12, 12, 1);
    a.back();
}
void second_program(Assembler& a) {
    const Label again = a.label();
    a.i(Op::il, 9, 5);
    a.bind(again);
    a.i(Op::shli, 10, 10, 1);
    a.i(Op::ai, 9, 9, -1);
    a.to(Op::brnz, 9, again);
    a.back();
}
void third_program(Assembler& a) {
    a.i(Op::ai, 10, 10, 3);
    a.back();
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = std::string(argv[1]) + "/";
    Assembler first(0x1000), second(kPlace), third(kPlace);
    main_program(first), second_program(second), third_program(third);
    return write(folder + "main.elf", first.elf(0x1000, "main")) && write(folder + "second.elf", second.elf(kPlace, "second")) && write(folder + "third.elf", third.elf(kPlace, "third")) ? 0 : 1;
}
