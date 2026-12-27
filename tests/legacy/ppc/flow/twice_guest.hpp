// setjmp and longjmp, and a thread switch made of OSSaveContext and OSLoadContext. twice.toml names the first five functions.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline int write_twice_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, 0x80003100);
    c.function("setjmp", {li(3, 0), blr()});
    c.function("longjmp", {blr()});                                 // 0x80003108: never translated
    c.function("setjmp_alias", {b("setjmp")});
    c.function("OSSaveContext", {li(3, 0), blr()});                 // 0x80003110
    c.function("OSLoadContext", {blr()});                           // 0x80003118

    const auto prologue = [](std::vector<Word> code) {
        code.insert(code.begin(), {mflr(0), i(Op::stwu, 1, -48, 1), i(Op::stw, 0, 52, 1), i(Op::stw, 31, 44, 1), i(Op::stw, 30, 40, 1), i(Op::stw, 29, 36, 1), i(Op::stw, 28, 32, 1)});
        for (const Word& w : {i(Op::lwz, 28, 32, 1), i(Op::lwz, 29, 36, 1), i(Op::lwz, 30, 40, 1), i(Op::lwz, 31, 44, 1), i(Op::lwz, 0, 52, 1), mtlr(0), i(Op::addi, 1, 1, 48), blr()}) code.push_back(w);
        return code;
    };
    // Overwrites registers that belong to its caller, and never comes back.
    c.function("deep", {mflr(0), i(Op::stwu, 1, -64, 1), i(Op::stw, 0, 68, 1), li(28, 0), li(29, 0), li(30, 0), li(31, 0), bl("longjmp"), li(3, -2), blr()});
    // u32 catch(buf, n, v): what setjmp gives the second time, plus n
    c.function("catch", prologue({mr(30, 3), mr(31, 4), mr(29, 5), bl("setjmp_alias"), i(Op::cmpi, 0, 0, 3, 0), bne(5), mr(3, 30), mr(4, 29), bl("deep"), li(3, -1), i(Op::add, 3, 3, 31)}));
    // u32 retry(buf, limit): goes back to the same place until setjmp has given `limit`
    c.function("retry", prologue({mr(30, 3), mr(31, 4), bl("setjmp"), i(Op::cmp, 0, 0, 3, 31), beq(5), i(Op::addi, 4, 3, 1), mr(3, 30), bl("longjmp"), li(3, -1), nop()}));
    // A thread: worker(own context, the other's, log, rounds): log = {count, whose turn ...}
    c.function("worker", prologue({mr(31, 3), mr(30, 4), mr(29, 5), mr(28, 6),
        /* 4 */ i(Op::lwz, 7, 0, 29), i(Op::addi, 7, 7, 1), i(Op::stw, 7, 0, 29), i(Op::add, 8, 7, 7), i(Op::add, 8, 8, 8), i(Op::stwx, 31, 29, 8),
        /* 10 */ mr(3, 31), bl("OSSaveContext"), i(Op::cmpi, 0, 0, 3, 0), bne(3), mr(3, 30), bl("OSLoadContext"),
        /* 16 */ i(Op::addi, 28, 28, -1), i(Op::cmpi, 0, 0, 28, 0), bne(-14), li(3, 0x77)}));

    Program p = c.program(c.address("catch"), 0x80010000, {}, 0x1000);
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
