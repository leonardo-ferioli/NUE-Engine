// The guest of test_fpu_allegrex: every instruction of the PSP's coprocessor 1. The functions of fpu_instructions.hpp take a block of memory in a0: two operands at 0 and 4, fcr31 for the operation at 12; they
// leave the result at 8 and fcr31 after the operation at 16.
#include "fpu_instructions.hpp"
#include "mips/asm/assembler.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static constexpr unsigned S = 0x10, W = 0x14;

static void one_by_one(Assembler& a) {
    for (const fpu_guest::Instruction& i : fpu_guest::instructions(false)) {
        a.function(i.name);
        a.lw(t0, 12, a0);
        a.ctc1(t0, 31);
        a.lwc1(1, 0, a0);                                                                          // odd registers are registers like the others
        a.lwc1(2, 4, a0);
        a.lwc1(3, 8, a0);
        const bool compares = i.kind == fpu_guest::Kind::compare, two = compares || (i.kind == fpu_guest::Kind::arithmetic && i.symbol != 'r');
        a.cop1(i.format, two ? 2 : 0, 1, compares ? 0 : 3, i.function);
        a.swc1(3, 8, a0);
        a.cfc1(t1, 31);
        a.ctc1(zero, 31);
        a.jr(ra);
        a.sw(t1, 16, a0);
    }
}

// int <name>(float f12, float f13, int before): the condition is set to `before`, then c.eq.s and the branch, with `nops` instructions between them. 1 when it is taken, 100 more when its slot ran, 1000 more when
// cfc1 finds the new condition afterwards.
static void branch(Assembler& a, const std::string& name, unsigned which, unsigned nops) {
    auto taken = a.label(), end = a.label();
    a.function(name);
    a.sll(t0, a0, 23);
    a.ctc1(t0, 31);
    a.move(v0, zero);
    a.nop();
    a.cop1(S, 13, 12, 0, 0x32);
    for (unsigned n = 0; n < nops; ++n) a.nop();
    a.branch(0x11, Reg(0x08), Reg(which), taken);
    a.addiu(v0, v0, 100);
    a.b(end);
    a.nop();
    a.bind(taken);
    a.addiu(v0, v0, 1);
    a.bind(end);
    a.cfc1(t1, 31);
    a.srl(t1, t1, 23);
    a.andi(t1, t1, 1);
    a.addiu(t2, zero, 1000);
    a.movz(t2, zero, t1);
    a.jr(ra);
    a.addu(v0, v0, t2);
}

static void functions(Assembler& a) {
    const char* const names[4] = {"f", "t", "fl", "tl"};
    for (unsigned which = 0; which < 4; ++which) for (unsigned nops = 0; nops < 2; ++nops) branch(a, std::string(nops ? "branch_" : "early_branch_") + names[which], which, nops);

    // int into_branch(float f12, float f13, int skip): c.lt.s, then c.eq.s with bc1t right behind it, to which `skip` jumps past c.eq.s. The branch sees c.lt.s both ways: 1 when it is taken
    {
        auto at_branch = a.label(), taken = a.label();
        a.function("into_branch");
        a.cop1(S, 13, 12, 0, 0x3C);
        a.nop();
        a.bne(a0, zero, at_branch);
        a.addiu(v0, zero, 1);
        a.cop1(S, 13, 12, 0, 0x32);
        a.bind(at_branch);
        a.bc1t(taken);
        a.nop();
        a.move(v0, zero);
        a.bind(taken);
        a.jr(ra);
        a.nop();
    }

    // int slot_compare(float f12, float f13): a comparison in the slot of a branch that is not taken, and bc1t behind it: 1 when that one is taken. The condition before is false
    {
        auto elsewhere = a.label(), taken = a.label();
        a.function("slot_compare");
        a.ctc1(zero, 31);
        a.addiu(v0, zero, 1);
        a.beq(v0, zero, elsewhere);
        a.cop1(S, 13, 12, 0, 0x32);
        a.bc1t(taken);
        a.nop();
        a.move(v0, zero);
        a.bind(taken);
        a.jr(ra);
        a.nop();
        a.bind(elsewhere);
        a.jr(ra);
        a.addiu(v0, zero, -1);
    }

    // The four modes one after the other in one function, with operands that the compiler knows: 1 + 2^-30, -1 - 2^-30, 2.5 as a word, sqrt(2), 16777217 as a single, and what cfc1 reads: six words a mode at a0
    a.function("all_modes");
    a.lui(t0, 0x3F80);
    a.mtc1(t0, 2);
    a.lui(t0, 0x3080);
    a.mtc1(t0, 4);
    a.lui(t0, 0x4020);
    a.mtc1(t0, 6);
    a.lui(t0, 0x4000);
    a.mtc1(t0, 8);
    a.li(t0, 16777217);
    a.mtc1(t0, 10);
    a.cop1(S, 0, 2, 12, 7);                                                                         // -1
    for (unsigned mode = 0; mode < 4; ++mode) {
        const int32_t to = int32_t(24 * mode);
        a.addiu(t0, zero, int32_t(mode));
        a.ctc1(t0, 31);
        a.nop();
        a.cop1(S, 4, 2, 14, 0);
        a.swc1(14, to, a0);
        a.cop1(S, 4, 12, 14, 1);
        a.swc1(14, to + 4, a0);
        a.cop1(S, 0, 6, 14, 0x24);
        a.swc1(14, to + 8, a0);
        a.cop1(S, 0, 8, 14, 4);
        a.swc1(14, to + 12, a0);
        a.cop1(W, 0, 10, 14, 0x20);
        a.swc1(14, to + 16, a0);
        a.cfc1(t1, 31);
        a.sw(t1, to + 20, a0);
    }
    a.ctc1(zero, 31);
    a.jr(ra);
    a.nop();

    // void control_registers(int* out): cfc1 of 0 before and after ctc1 to it, cfc1 of 28, cfc1 of 31 after every bit but the enables was written to it. (The console stops when E is written: the bit is left out.)
    a.function("control_registers");
    a.cfc1(t1, 0);
    a.sw(t1, 0, a0);
    a.li(t0, 0xDEADBEEF);
    a.ctc1(t0, 0);
    a.cfc1(t1, 0);
    a.sw(t1, 4, a0);
    a.cfc1(t1, 28);
    a.sw(t1, 8, a0);
    a.li(t0, 0xFFFDF07F);
    a.ctc1(t0, 31);
    a.cfc1(t1, 31);
    a.sw(t1, 12, a0);
    a.ctc1(zero, 31);
    a.jr(ra);
    a.nop();

    // float length(const float* v): the root of a sum of squares, float arguments and result
    a.function("length");
    a.lwc1(4, 0, a0);
    a.lwc1(5, 4, a0);
    a.lwc1(6, 8, a0);
    a.cop1(S, 4, 4, 4, 2);
    a.cop1(S, 5, 5, 5, 2);
    a.cop1(S, 6, 6, 6, 2);
    a.cop1(S, 5, 4, 4, 0);
    a.cop1(S, 6, 4, 4, 0);
    a.jr(ra);
    a.cop1(S, 0, 4, 0, 4);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    one_by_one(a);
    functions(a);
    return write_guest(argv[1], "fpu_allegrex", a.program(Profile::allegrex, "fpu_allegrex"), "prefix = \"fpu32_\"");
}
