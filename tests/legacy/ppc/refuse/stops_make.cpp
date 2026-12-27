// One function per thing that cannot be translated, and one that can.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Code c(Cpu::Gekko, 0x80003100);
    c.function("fine", {li(3, 5), blr()});
    c.function("word", {li(3, 1), i(Op::cmpi, 0, 0, 4, 0), beq(2), raw(1), blr()});       // it stops when it gets there, and not before
    c.function("wide", {i(Op::ld, 3, 8, 4), blr()});
    c.function("away", {raw(0x48000000 | ((0x80007000 - c.here()) & 0x03FFFFFC))});
    c.function("call_away", {mflr(0), raw(0x48000001 | ((0x80007000 - (c.here() + 4)) & 0x03FFFFFC)), mtlr(0), blr()});
    c.function("counted", {i(Op::bcctr, {16, 0}), blr()});
    c.function("last", {li(3, 1)});
    std::string error;
    if (save(c.program(c.address("fine")), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
