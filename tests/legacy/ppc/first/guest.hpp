// The first guest of the family: the integer instructions a loop and a call need, an indirect call, an import far away from the code, a system call.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline int write_first_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, 0x80003100);
    // u32 add(a, b)
    c.function("add", {i(Op::add, 3, 3, 4), blr()});
    // u32 fold(const u32* values, u32 count, u32 (*fn)(u32, u32))
    c.function("fold", {
        mflr(0), i(Op::stwu, 1, -32, 1), i(Op::stw, 0, 36, 1), i(Op::stw, 31, 28, 1), i(Op::stw, 30, 24, 1), i(Op::stw, 29, 20, 1),
        mr(31, 3), mr(30, 4), mr(29, 5), li(3, 0),
        i(Op::lwz, 4, 0, 31), mtctr(29), bctrl(), i(Op::addi, 31, 31, 4), i(Op::addi, 30, 30, -1), i(Op::cmpi, 0, 0, 30, 0), bne(-6),
        i(Op::lwz, 29, 20, 1), i(Op::lwz, 30, 24, 1), i(Op::lwz, 31, 28, 1), i(Op::lwz, 0, 36, 1), mtlr(0), i(Op::addi, 1, 1, 32), blr()});
    // u32 sum(const u32* values, u32 count): with CTR
    c.function("sum", {mtctr(4), li(5, 0), i(Op::addi, 3, 3, -4), i(Op::lwzu, 6, 4, 3), i(Op::add, 5, 5, 6), bdnz(-2), mr(3, 5), blr()});
    // u32 twice(a, b): add(add(a, b), b), then tells the host
    const uint32_t twice = c.function("twice", {
        mflr(0), i(Op::stwu, 1, -32, 1), i(Op::stw, 0, 36, 1), i(Op::stw, 31, 28, 1), mr(31, 4), bl("add"), mr(4, 31), bl("add"),
        raw(0x48000001) /* bl the import */, i(Op::lwz, 31, 28, 1), i(Op::lwz, 0, 36, 1), mtlr(0), i(Op::addi, 1, 1, 32), blr()});
    c.function("ask", {li(11, 403), i(Op::sc, {}), blr()});
    Program p = c.program(c.address("sum"), 0x80010000, {1, 2, 3, 4, 5}, 64);
    p.imports.push_back({0xC0000008, "host", "report", 0, false});
    p.targets.push_back({twice + 8 * 4, kPpcAbsolute, 0xC0000008, kPpcAbsolute, 10});
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
