// The guest of test_fpu_vr4300: every instruction of the Nintendo 64's coprocessor 1.
//
// The functions of fpu_instructions.hpp take a block of memory in a0: two operands of 64 bits at 0 and 8, fcr31 for the operation at 24; they leave the whole destination register at 16 and fcr31 after the
// operation at 28. The others say what they do where they are written. Those named full_ and half_ follow n64-systemtest, src/tests/cop1/full_vs_half_mode.rs (MIT, (c) 2021 lemmy-64, commit 196f5421: licence in
// src/legacy/mips/licenses/lemmy-64__n64-systemtest.txt): the same instructions with the same registers.
#include "fpu_instructions.hpp"
#include "mips/asm/assembler.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static constexpr unsigned S = 0x10, D = 0x11, W = 0x14, L = 0x15;

static void ldc1(Assembler& a, unsigned ft, int32_t offset, Reg base) { a.op_i(0x35, base, Reg(ft), offset); }
static void sdc1(Assembler& a, unsigned ft, int32_t offset, Reg base) { a.op_i(0x3D, base, Reg(ft), offset); }
static void dmfc1(Assembler& a, Reg rt, unsigned fs) { a.word(0x11u << 26 | 1u << 21 | unsigned(rt) << 16 | fs << 11); }
static void dmtc1(Assembler& a, Reg rt, unsigned fs) { a.word(0x11u << 26 | 5u << 21 | unsigned(rt) << 16 | fs << 11); }

static void one_by_one(Assembler& a) {
    for (const fpu_guest::Instruction& i : fpu_guest::instructions(true)) {
        a.function(i.name);
        a.lw(t0, 24, a0);
        a.ctc1(t0, 31);
        ldc1(a, 2, 0, a0);
        ldc1(a, 6, 8, a0);
        ldc1(a, 4, 16, a0);
        const bool compares = i.kind == fpu_guest::Kind::compare, two = compares || (i.kind == fpu_guest::Kind::arithmetic && i.symbol != 'r');
        a.cop1(i.format, two ? 6 : 0, 2, compares ? 0 : 4, i.function);
        sdc1(a, 4, 16, a0);
        a.cfc1(t1, 31);
        a.ctc1(zero, 31);
        a.jr(ra);
        a.sw(t1, 28, a0);
    }
}

// Moves, loads and stores of the registers 0 to 7. A test chooses FR, puts what it wants in the registers and looks at them afterwards.
static void registers(Assembler& a) {
    a.function("read_words");                                                                      // mfc1 of 0 to 7, stored as doublewords at a0: their sign is extended
    for (unsigned n = 0; n < 8; ++n) { a.mfc1(t0, n); a.sd(t0, int32_t(8 * n), a0); }
    a.jr(ra);
    a.nop();
    a.function("read_longs");
    for (unsigned n = 0; n < 8; ++n) { dmfc1(a, t0, n); a.sd(t0, int32_t(8 * n), a0); }
    a.jr(ra);
    a.nop();
    a.function("write_words");                                                                     // mtc1 to 0 to 3
    for (unsigned n = 0; n < 4; ++n) { a.lw(t0, int32_t(4 * n), a0); a.mtc1(t0, n); }
    a.jr(ra);
    a.nop();
    a.function("write_longs");                                                                     // dmtc1 to 0, 2, 4, 5, 6, 7
    for (const unsigned n : {0u, 2u, 4u, 5u, 6u, 7u}) { a.ld(t0, int32_t(8 * n), a0); dmtc1(a, t0, n); }
    a.jr(ra);
    a.nop();
    a.function("load");                                                                            // lwc1 of 0 to 3, ldc1 of 4 to 7
    for (unsigned n = 0; n < 4; ++n) a.lwc1(n, int32_t(4 * n), a0);
    for (unsigned n = 4; n < 8; ++n) ldc1(a, n, int32_t(8 * n - 16), a0);
    a.jr(ra);
    a.nop();
    a.function("store");                                                                           // swc1 of 0 to 7, then sdc1
    for (unsigned n = 0; n < 8; ++n) a.swc1(n, int32_t(4 * n), a0);
    for (unsigned n = 0; n < 8; ++n) sdc1(a, n, int32_t(32 + 8 * n), a0);
    a.jr(ra);
    a.nop();
}

// add, sub, mul: destinations 0 to 8 of (28, 30), (29, 30), (28, 31); div to 9 to 11; sqrt, abs, neg, mov of an even and an odd register to 12 to 19
static void operations(Assembler& a, const char* name, unsigned format) {
    a.function(name);
    unsigned to = 0;
    for (const unsigned function : {0u, 1u, 2u}) {
        a.cop1(format, 30, 28, to++, function);
        a.cop1(format, 30, 29, to++, function);
        a.cop1(format, 31, 28, to++, function);
    }
    for (unsigned n = 0; n < 3; ++n) a.cop1(format, 30, 28, to++, 3);
    for (const unsigned function : {4u, 5u, 7u, 6u}) {
        const unsigned from = function == 5 ? 28 : 30;
        a.cop1(format, 0, from, to++, function);
        a.cop1(format, 0, from + 1, to++, function);
    }
    a.jr(ra);
    a.nop();
}
// cvt from the other format, from a long and from a word (24 to 27) to 0 to 5; cvt, round, trunc, ceil, floor to a word and to a long, of 30 and 31, to 6 to 25
static void conversions(Assembler& a, const char* name, unsigned format) {
    a.function(name);
    const unsigned to_this = format == S ? 0x20 : 0x21;
    a.cop1(format == S ? D : S, 0, 26, 0, to_this);
    a.cop1(format == S ? D : S, 0, 27, 1, to_this);
    a.cop1(L, 0, 24, 2, to_this);
    a.cop1(L, 0, 25, 3, to_this);
    a.cop1(W, 0, 24, 4, to_this);
    a.cop1(W, 0, 25, 5, to_this);
    unsigned to = 6;
    for (const unsigned function : {0x24u, 0x0Cu, 0x0Du, 0x0Eu, 0x0Fu, 0x25u, 0x08u, 0x09u, 0x0Au, 0x0Bu}) {
        a.cop1(format, 0, 30, to++, function);
        a.cop1(format, 0, 31, to++, function);
    }
    a.jr(ra);
    a.nop();
}

// int <name>(float f12, float f14): 1 when the branch behind c.eq.s is taken; 100 more when its slot ran
static void branch(Assembler& a, const char* name, unsigned which) {
    auto taken = a.label(), end = a.label();
    a.function(name);
    a.move(v0, zero);
    a.cop1(S, 14, 12, 0, 0x32);
    a.nop();
    a.branch(0x11, Reg(0x08), Reg(which), taken);
    a.addiu(v0, v0, 100);
    a.b(end);
    a.nop();
    a.bind(taken);
    a.addiu(v0, v0, 1);
    a.bind(end);
    a.jr(ra);
    a.nop();
}

static void functions(Assembler& a) {
    branch(a, "branch_f", 0);
    branch(a, "branch_t", 1);
    branch(a, "branch_fl", 2);
    branch(a, "branch_tl", 3);

    // The four modes one after the other in one function, with operands that the compiler knows: 1 + 2^-30, -1 - 2^-30, 2.5 as a word, sqrt(2), 16777217 as a single. Six words a mode, the last one what cfc1
    // reads, to a0.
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
        const int32_t at = int32_t(24 * mode);
        a.addiu(t0, zero, int32_t(mode));
        a.ctc1(t0, 31);
        a.nop();
        a.cop1(S, 4, 2, 14, 0);
        a.swc1(14, at, a0);
        a.cop1(S, 4, 12, 14, 1);
        a.swc1(14, at + 4, a0);
        a.cop1(S, 0, 6, 14, 0x24);
        a.swc1(14, at + 8, a0);
        a.cop1(S, 0, 8, 14, 4);
        a.swc1(14, at + 12, a0);
        a.cop1(W, 0, 10, 14, 0x20);
        a.swc1(14, at + 16, a0);
        a.cfc1(t1, 31);
        a.sw(t1, at + 20, a0);
    }
    a.ctc1(zero, 31);
    a.jr(ra);
    a.nop();

    // unsigned to_unsigned(float): as IDO writes it. Towards zero, with the flags cleared; if one of them is set afterwards, once more with 2^31 less.
    {
        auto small = a.label(), bad = a.label(), end = a.label();
        a.function("to_unsigned");
        a.cfc1(t0, 31);
        a.addiu(t1, zero, 1);
        a.ctc1(t1, 31);
        a.nop();
        a.cop1(S, 0, 12, 4, 0x24);
        a.cfc1(t1, 31);
        a.nop();
        a.andi(t1, t1, 0x78);
        a.beq(t1, zero, small);
        a.lui(at, 0x4F00);
        a.mtc1(at, 4);
        a.addiu(t1, zero, 1);
        a.cop1(S, 4, 12, 4, 1);
        a.ctc1(t1, 31);
        a.nop();
        a.cop1(S, 0, 4, 4, 0x24);
        a.cfc1(t1, 31);
        a.nop();
        a.andi(t1, t1, 0x78);
        a.bne(t1, zero, bad);
        a.nop();
        a.mfc1(v0, 4);
        a.lui(at, 0x8000);
        a.b(end);
        a.or_(v0, v0, at);
        a.bind(bad);
        a.b(end);
        a.addiu(v0, zero, -1);
        a.bind(small);
        a.mfc1(v0, 4);
        a.nop();
        a.bltz(v0, bad);
        a.nop();
        a.bind(end);
        a.ctc1(t0, 31);
        a.jr(ra);
        a.nop();
    }

    // double average(const double* p, int count), 0 for none: a loop with doubles, cvt.d.w and a branch on a comparison
    {
        auto loop = a.label(), none = a.label();
        a.function("average");
        a.mtc1(a1, 4);
        dmtc1(a, zero, 0);
        a.cop1(W, 0, 4, 4, 0x21);
        dmtc1(a, zero, 6);
        a.nop();
        a.cop1(D, 6, 4, 0, 0x32);                                                                  // c.eq.d count, 0
        a.nop();
        a.bc1t(none);
        a.nop();
        a.bind(loop);
        ldc1(a, 8, 0, a0);
        a.addiu(a1, a1, -1);
        a.addiu(a0, a0, 8);
        a.bne(a1, zero, loop);
        a.cop1(D, 8, 0, 0, 0);
        a.cop1(D, 4, 0, 0, 3);
        a.bind(none);
        a.jr(ra);
        a.nop();
    }

    // float changed_mode(float, float): adds in the mode that a0 says and leaves with that mode set
    a.function("changed_mode");
    a.ctc1(a2, 31);
    a.nop();
    a.cop1(S, 14, 12, 0, 0);
    a.jr(ra);
    a.nop();
    // Control registers that cannot be written, and what cannot be read, to a0: cfc1 of 0 before and after ctc1 to it, cfc1 of 31 after every bit but E and the enables was written to it
    a.function("control_registers");
    a.addiu(t0, zero, 0x123);
    a.ctc1(t0, 0);
    a.cfc1(t1, 0);
    a.sw(t1, 0, a0);
    a.li(t0, 0xFFFDF07C);
    a.ctc1(t0, 31);
    a.cfc1(t1, 31);
    a.sd(t1, 8, a0);
    a.ctc1(zero, 31);
    a.jr(ra);
    a.nop();
}

static void compares(Assembler& a) {                                                               // half_compares(int* out): c.eq.s of (0, 2), (5, 4), (4, 5), (5, 5)
    a.function("half_compares");
    int32_t at = 0;
    constexpr unsigned pairs[4][2] = {{0, 2}, {5, 4}, {4, 5}, {5, 5}};
    for (const auto& pair : pairs) {
        auto same = a.label();
        a.addiu(t0, zero, 1);
        a.cop1(S, pair[1], pair[0], 0, 0x32);
        a.nop();
        a.bc1t(same);
        a.nop();
        a.addiu(t0, zero, 0);
        a.bind(same);
        a.sw(t0, at, a0);
        at += 4;
    }
    a.jr(ra);
    a.nop();
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000, true);
    one_by_one(a);
    registers(a);
    operations(a, "operations_s", S);
    operations(a, "operations_d", D);
    conversions(a, "conversions_s", S);
    conversions(a, "conversions_d", D);
    compares(a);
    functions(a);
    return write_guest(argv[1], "fpu_vr4300", a.program(Profile::vr4300, "fpu_vr4300"), "runtime_header = \"mips/pipeline_big_endian.h\"\nprefix = \"fpu64_\"\nfiles = 2");
}
