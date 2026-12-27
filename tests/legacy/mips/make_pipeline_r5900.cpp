// The guests of test_pipeline_r5900: whole-number code of the PlayStation 2's main processor, with checked returns and checkpoints; and a small one with what the tool cannot translate, which `allow_unresolved` lets
// through.
#include "mips/pipeline_parts.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static void single_instructions(Assembler& a) {
    const auto three = [&](const char* name, unsigned function) { a.function(name); a.op_r(0, a0, a1, v0, 0, function); a.jr(ra); a.nop(); };                         // op v0, a0, a1
    const auto fixed = [&](const char* name, unsigned function, unsigned amount) { a.function(name); a.op_r(0, zero, a0, v0, amount, function); a.jr(ra); a.nop(); };
    three("op_addu", 0x21); three("op_daddu", 0x2D); three("op_slt", 0x2A); three("op_sltu", 0x2B); three("op_movz", 0x0A); three("op_movn", 0x0B); three("op_or", 0x25); three("op_add", 0x20);
    fixed("op_sra_4", 0x03, 4); fixed("op_srl_4", 0x02, 4); fixed("op_dsra32_0", 0x3F, 0); fixed("op_dsrl_4", 0x3A, 4);
    a.function("op_srav");
    a.srav(v0, a0, a1);
    a.jr(ra);
    a.nop();
    // Loads into v0 from a0 + 0 and a0 + 1. What v0 held before is the test's choice.
    const struct { const char* name; unsigned op; } loads[] = {{"lb", 0x20}, {"lbu", 0x24}, {"lh", 0x21}, {"lhu", 0x25}, {"lw", 0x23}, {"lwu", 0x27}, {"ld", 0x37}, {"lwl", 0x22}, {"lwr", 0x26}, {"ldl", 0x1A}, {"ldr", 0x1B}};
    for (const auto& l : loads) for (const int32_t offset : {0, 1}) {
        a.function(std::string("load_") + l.name + (offset ? "_1" : "_0"));
        a.op_i(l.op, a0, v0, offset);
        a.jr(ra);
        a.nop();
    }
    // mfhi and mflo copy 64 bits; mthi and mtlo too
    a.function("op_mfhi");
    a.mfhi(v0);
    a.jr(ra);
    a.mflo(v1);
    a.function("op_mthi");
    a.mthi(a0);
    a.jr(ra);
    a.mtlo(a1);
}

static void control(Assembler& a) {
    // Branches compare 64 bits.
    {
        auto taken = a.label();
        a.function("equal");
        a.beq(a0, a1, taken);
        a.nop();
        a.jr(ra);
        a.addiu(v0, zero, 0);
        a.bind(taken);
        a.jr(ra);
        a.addiu(v0, zero, 1);
    }
    // Waits until the DMA channels it asked for are done: bc0f to itself
    {
        auto loop = a.label();
        a.function("wait_condition");
        a.bind(loop);
        a.word(0x10u << 26 | 0x08u << 21 | 0u << 16 | 0xFFFF);           // bc0f loop
        a.nop();
        a.jr(ra);
        a.addiu(v0, zero, 3);
    }
    // long total(long n) { return n ? n + total(n - 1) : 0; }: ra and n are kept as doublewords. pref on the way.
    {
        auto self = a.label(), more = a.label();
        a.function("total");
        a.bind(self);
        a.bne(a0, zero, more);
        a.daddu(v0, zero, zero);
        a.jr(ra);
        a.nop();
        a.bind(more);
        a.daddiu(sp, sp, -32);
        a.sd(ra, 16, sp);
        a.sd(a0, 0, sp);
        a.op_i(0x33, sp, zero, 0);
        a.jal(self);
        a.daddiu(a0, a0, -1);
        a.ld(ra, 16, sp);
        a.ld(t0, 0, sp);
        a.daddu(v0, v0, t0);
        a.jr(ra);
        a.daddiu(sp, sp, 32);
    }
    // di ; ei ; sync ; v0 = Count
    a.function("interrupts");
    a.word(0x42000039);
    a.word(0x42000038);
    a.word(0x0000000F);
    a.mfc0(v0, 9);
    a.jr(ra);
    a.nop();
}

// tests/cpu/ee/branchdelay.cpp, test_beq: four branches one after the other, each in the slot of the one before
static void stacked_branches(Assembler& a) {
    Assembler::Label target[4], skip = a.label();
    for (Assembler::Label& l : target) l = a.label();
    a.function("stacked_branches");
    a.addiu(v0, zero, -1);
    a.addiu(t0, zero, 0);
    for (const Assembler::Label& l : target) a.beq(t0, t0, l);
    a.nop();
    for (int k = 0; k < 4; ++k) {
        a.bind(target[k]);
        a.addiu(v0, zero, k + 1);
        a.j(skip);
        a.nop();
    }
    a.bind(skip);
    a.jr(ra);
    a.nop();
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    basics(a);
    delay_slots(a);
    recorded_delay_slots(a, true);
    division(a, false);
    unaligned(a, false);
    long_jump(a);
    calls_to_the_host(a);
    traps(a);
    single_instructions(a);
    control(a);
    int code = write_guest(argv[1], "pipeline_r5900", a.program(Profile::r5900, "pipeline_r5900"), "prefix = \"ee_\"\nchecked_returns = true\ncheckpoints = true");

    Assembler u(0x00010000);
    stacked_branches(u);
    u.function("reaches_nonsense");
    u.addiu(v0, zero, 4);
    u.word(0xEC000000);                                                  // coprocessor 3: there is none
    u.jr(ra);
    u.addiu(v0, v0, 1);                                                  // nobody knows whether this is code: it is not translated
    code |= write_guest(argv[1], "pipeline_unresolved", u.program(Profile::r5900, "pipeline_unresolved"), "prefix = \"bad_\"\nchecked_returns = true\nallow_unresolved = true");
    return code;
}
