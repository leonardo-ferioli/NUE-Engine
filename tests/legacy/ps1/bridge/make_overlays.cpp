// Two overlays for the same address, each a program of its own. Both have a function at 0x80100000 that calls another one of theirs, and a counter in their data that it changes.
//   first:  f(x) = x + 100          second:  f(x) = 2 * (x + 1000)
#include "mips/asm/assembler.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static int overlay(const char* folder, const std::string& name, uint64_t key, int32_t amount, bool twice) {
    Assembler a(0x80100000);
    auto helper = a.label(), counter = a.label();
    a.function("entry");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.la(t0, counter);
    a.lw(t1, 0, t0);
    a.nop();
    a.addiu(t1, t1, 1);
    a.sw(t1, 0, t0);
    a.jal(helper);
    a.addiu(a0, a0, amount);
    a.lw(ra, 20, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);
    a.function("helper");
    a.bind(helper);
    if (twice) a.addu(a0, a0, a0);
    a.jr(ra);
    a.move(v0, a0);
    a.end_function();
    a.bind(counter);
    a.word(0);
    Program p = a.program(Profile::r3000a, name);
    p.sections[0].name = name;
    p.sections[0].key = key;
    return write_guest(folder, name, p, "runtime_header = \"nue_legacy/ps1/bridge/recomp.h\"\nprefix = \"" + name + "_\"\nchecked_returns = true\ncheckpoints = true");
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const int code = overlay(argv[1], "ps1_bridge_first", 1, 100, false);
    return code ? code : overlay(argv[1], "ps1_bridge_second", 2, 1000, true);
}
