// The guest of test_pipeline_vr4300: big-endian, 64-bit registers, branches that skip their slot, traps, ll and sc, code that shares an address, a function of the game that the host replaces. No checked returns and
// no checkpoints, as a program whose system library is the host's.
#include "mips/pipeline_parts.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static constexpr uint32_t kOverlay = 0x00040000;

// The operands travel through memory, as doublewords at a0 and a0 + 8; the result goes to a0 + 16, and for the multiplier hi goes to a0 + 24.
static void doublewords(Assembler& a) {
    const auto start = [&](const char* name) { a.function(name); a.ld(t0, 0, a0); a.ld(t1, 8, a0); };
    const auto end = [&] { a.jr(ra); a.sd(v0, 16, a0); };
    const auto three = [&](const char* name, unsigned function) { start(name); a.op_r(0, t0, t1, v0, 0, function); end(); };      // op v0, t0, t1
    const auto shift = [&](const char* name, unsigned function) { start(name); a.op_r(0, t1, t0, v0, 0, function); end(); };      // op v0, t0, t1 (the amount)
    const auto fixed = [&](const char* name, unsigned function, unsigned amount) { start(name); a.op_r(0, zero, t0, v0, amount, function); end(); };
    const auto number = [&](const char* name, unsigned op, int32_t imm) { start(name); a.op_i(op, t0, v0, imm); end(); };
    const auto product = [&](const char* name, unsigned function) {
        start(name);
        a.op_r(0, t0, t1, zero, 0, function);
        a.mflo(v0);
        a.mfhi(v1);
        a.sd(v1, 24, a0);
        end();
    };
    three("op_addu", 0x21); three("op_subu", 0x23); three("op_and", 0x24); three("op_or", 0x25); three("op_xor", 0x26); three("op_nor", 0x27); three("op_slt", 0x2A); three("op_sltu", 0x2B);
    three("op_daddu", 0x2D); three("op_dsubu", 0x2F);
    shift("op_sllv", 0x04); shift("op_srlv", 0x06); shift("op_srav", 0x07); shift("op_dsllv", 0x14); shift("op_dsrlv", 0x16); shift("op_dsrav", 0x17);
    fixed("op_sll_5", 0x00, 5); fixed("op_srl_5", 0x02, 5); fixed("op_sra_5", 0x03, 5); fixed("op_dsll_5", 0x38, 5); fixed("op_dsrl_5", 0x3A, 5); fixed("op_dsra_5", 0x3B, 5);
    fixed("op_dsll32_5", 0x3C, 5); fixed("op_dsrl32_5", 0x3E, 5); fixed("op_dsra32_5", 0x3F, 5);
    number("op_addiu", 0x09, -5); number("op_daddiu", 0x19, -5); number("op_slti", 0x0A, -5); number("op_sltiu", 0x0B, -5); number("op_andi", 0x0C, 0xF0F0); number("op_ori", 0x0D, 0xF0F0);
    number("op_xori", 0x0E, 0xF0F0);
    product("op_mult", 0x18); product("op_multu", 0x19); product("op_div", 0x1A); product("op_divu", 0x1B); product("op_dmult", 0x1C); product("op_dmultu", 0x1D); product("op_ddiv", 0x1E);
    product("op_ddivu", 0x1F);
    a.function("op_lui");
    a.lui(v0, 0x8000);
    a.jr(ra);
    a.sd(v0, 16, a0);
    // The forms that raise an exception. v0 is 5 before, and stays so then.
    for (const bool subtract : {false, true}) {
        start(subtract ? "op_dsub" : "op_dadd");
        a.addiu(v0, zero, 5);
        a.op_r(0, t0, t1, v0, 0, subtract ? 0x2E : 0x2C);
        end();
    }
    start("op_daddi");
    a.addiu(v0, zero, 5);
    a.op_i(0x18, t0, v0, 1);
    end();
}

static void memory64(Assembler& a) {
    a.function("load_word");                                             // lw and lwu of the word at a0: to a1, a1 + 8
    a.lw(t0, 0, a0);
    a.lwu(t1, 0, a0);
    a.sd(t0, 0, a1);
    a.jr(ra);
    a.sd(t1, 8, a1);
    a.function("copy_unaligned");                                        // the doubleword at a0 (any alignment) to a1 (any alignment)
    a.ldl(t0, 0, a0);
    a.ldr(t0, 7, a0);
    a.sdl(t0, 0, a1);
    a.jr(ra);
    a.sdr(t0, 7, a1);
    // lwr that does not reach the first byte leaves the upper half of the register as it was. The register before: the doubleword at a1; after: to a1 + 8
    a.function("lwr_keeps_upper");
    a.ld(t0, 0, a1);
    a.lwr(t0, 0, a0);
    a.jr(ra);
    a.sd(t0, 8, a1);
    // the same as increment() on a doubleword, with a cache instruction on the way
    a.function("increment_doubleword");
    a.op_i(0x34, a0, t0, 0);
    a.op_i(0x2F, a0, Reg(0x15), 0);
    a.daddiu(t0, t0, 1);
    a.op_i(0x3C, a0, t0, 0);
    a.jr(ra);
    a.move(v0, t0);
}

static void branches(Assembler& a) {
    // Each likely branch: v0 = 1 when taken, 0 when not; v1 is 7 when its slot ran.
    const auto likely = [&](const char* name, unsigned op, Reg rt) {
        auto taken = a.label();
        a.function(name);
        a.ld(t0, 0, a0);
        a.ld(t1, 8, a0);
        a.addiu(v1, zero, 0);
        a.branch(op, t0, rt, taken);
        a.addiu(v1, zero, 7);
        a.jr(ra);
        a.addiu(v0, zero, 0);
        a.bind(taken);
        a.jr(ra);
        a.addiu(v0, zero, 1);
    };
    likely("likely_beq", 0x14, t1);
    likely("likely_bne", 0x15, t1);
    likely("likely_blez", 0x16, zero);
    likely("likely_bgtz", 0x17, zero);
    likely("likely_bltz", 0x01, Reg(0x02));
    likely("likely_bgez", 0x01, Reg(0x03));
    likely("plain_beq", 0x04, t1);                                       // the slot always runs
    likely("plain_bltz", 0x01, Reg(0x00));
    // A loop closed by a likely branch: the slot holds the first instruction of the next turn. Counts the words at a0 up to a zero.
    {
        auto loop = a.label(), none = a.label();
        a.function("count_words");
        a.lw(t0, 0, a0);
        a.beq(t0, zero, none);
        a.move(v0, zero);
        a.bind(loop);
        a.addiu(a0, a0, 4);
        a.addiu(v0, v0, 1);
        a.lw(t0, 0, a0);
        a.bnel(t0, zero, loop);
        a.addiu(v1, v1, 1);                                              // only on the way back
        a.bind(none);
        a.jr(ra);
        a.nop();
    }
    // Linking branches to another function. Taken: 42 from there. Not taken: the slot runs, or not for the likely one (7 in v1), and ra is written all the same (v0: the address after the slot).
    {
        auto answer = a.label();
        a.function("answer");
        a.bind(answer);
        a.jr(ra);
        a.addiu(v0, zero, 42);
        const struct { const char* name; unsigned rt; } forms[] = {{"call_if_positive", 0x11}, {"call_if_positive_likely", 0x13}};
        for (const auto& form : forms) {
            auto not_called = a.label();
            a.function(form.name);
            a.move(t3, ra);
            a.addiu(v0, zero, 0);
            a.addiu(v1, zero, 0);
            a.branch(0x01, a0, Reg(form.rt), answer);
            a.addiu(v1, zero, 7);
            a.bne(v0, zero, not_called);
            a.nop();
            a.move(v0, ra);
            a.bind(not_called);
            a.jr(t3);
            a.nop();
        }
    }
    // teq as a compiler guards a division with it; tgei, tltu
    a.function("guarded_division");
    a.div(a0, a1);
    a.word(unsigned(a1) << 21 | 0u << 16 | 7u << 6 | 0x34);
    a.mflo(v0);
    a.word(1u << 26 | unsigned(v0) << 21 | 0x08u << 16 | 100);
    a.word(unsigned(a0) << 21 | unsigned(a1) << 16 | 0x33);
    a.jr(ra);
    a.nop();
    // tlbp; dmtc0 and dmfc0 carry 64 bits, mtc0 the sign extension of 32; eret goes where the host says
    a.function("coprocessor");
    a.word(0x42000008);
    a.ld(t0, 0, a0);
    a.word(0x10u << 26 | 5u << 21 | unsigned(t0) << 16 | 30u << 11);
    a.mtc0(t0, 14);
    a.word(0x10u << 26 | 1u << 21 | unsigned(v0) << 16 | 30u << 11);
    a.sd(v0, 8, a0);
    a.word(0x42000018);
    a.function("after_eret");
    a.jr(ra);
    a.addiu(v0, zero, 88);
}

static void overlay(Program& p, const char* name, uint64_t key, int32_t amount) {
    Assembler a(kOverlay, true);
    a.function("entry");                                                 // the same name in both
    a.jr(ra);
    a.addiu(v0, a0, amount);
    a.function(name);
    a.jr(ra);
    a.addiu(v0, zero, amount);
    Program part = a.program(p.profile, name);
    ProgramSection s = part.sections[0];
    s.name = name;
    s.key = key;
    const uint32_t index = uint32_t(p.sections.size());
    p.sections.push_back(s);
    for (ProgramSymbol symbol : part.symbols) { symbol.section = index; p.symbols.push_back(symbol); }
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000, true);
    basics(a);
    delay_slots(a);
    unaligned(a, true);
    doublewords(a);
    calls_to_the_host(a);
    linked(a);
    traps(a);
    memory64(a);
    branches(a);
    a.function("in_overlay");
    a.addiu(sp, sp, -24);
    a.sd(ra, 16, sp);
    a.jal(kOverlay);
    a.nop();
    a.ld(ra, 16, sp);
    a.jr(ra);
    a.addiu(sp, sp, 24);
    // A function that the host replaces: `[host] functions` in the configuration. Its own code is never translated.
    auto replaced = a.label();
    const uint32_t stub = a.function("osReplaced");
    a.bind(replaced);
    a.word(0xEC000000);                                                  // not even an instruction: there is no coprocessor 3
    a.jr(ra);
    a.nop();
    a.function("calls_replaced");
    a.addiu(sp, sp, -24);
    a.sd(ra, 16, sp);
    a.jal(replaced);
    a.addiu(a0, a0, 1);
    a.ld(ra, 16, sp);
    a.sll(v0, v0, 1);
    a.jr(ra);
    a.addiu(sp, sp, 24);
    Program p = a.program(Profile::vr4300, "pipeline_vr4300");
    overlay(p, "ovl_a", 0x1000, 100);
    overlay(p, "ovl_b", 0x2000, 200);
    char host[160];
    std::snprintf(host, sizeof host, "[host]\nfunctions = [ { address = 0x%X, name = \"osReplaced\", library = \"libultra\" } ]\n", stub);
    return write_guest(argv[1], "pipeline_vr4300", p, std::string("runtime_header = \"mips/pipeline_big_endian.h\"\nprefix = \"n64_\"\n") + host);
}
