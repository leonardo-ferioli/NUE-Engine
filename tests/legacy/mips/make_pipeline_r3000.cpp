// The guest of test_pipeline_r3000: a program for the R3000A as a PlayStation game is recompiled, with checked returns and checkpoints, memory in three views and device registers. Beside it, the programs that
// the tool must refuse.
#include "mips/pipeline_parts.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static constexpr uint32_t kHostStub = 0x80000100, kOverlay = 0x80040000;

static std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%08X", v);
    return text;
}

static void system_calls(Assembler& a) {
    // syscall 5 ; break 7 (the code where an assembler for this processor puts it) ; the value that the host left in v0
    a.function("ask");
    a.syscall(5);
    a.break_(7 << 10);
    a.jr(ra);
    a.nop();
    // A system call in the slot of a branch: the program goes on in two places. v0: 1 when taken.
    {
        auto taken = a.label();
        a.function("ask_in_slot");
        a.bne(a0, zero, taken);
        a.syscall(6);
        a.jr(ra);
        a.addiu(v0, zero, 0);
        a.bind(taken);
        a.jr(ra);
        a.addiu(v0, zero, 1);
    }
    // add, addi and sub raise an exception when the result does not fit, and write nothing then
    a.function("add_checked");
    a.addiu(v0, zero, 123);
    a.add(v0, a0, a1);
    a.jr(ra);
    a.nop();
    a.function("addi_checked");
    a.addiu(v0, zero, 123);
    a.addi(v0, a0, 100);
    a.jr(ra);
    a.nop();
    a.function("sub_checked");
    a.addiu(v0, zero, 123);
    a.op_r(0, a0, a1, v0, 0, 0x22);
    a.jr(ra);
    a.nop();
    // Status is read, changed and written; rfe in the slot of the jump that ends an exception
    a.function("status");
    a.mfc0(t0, 12);
    a.nop();
    a.ori(t0, t0, 1);
    a.mtc0(t0, 12);
    a.move(v0, t0);
    a.jr(ra);
    a.word(0x42000010);
    // mfc0 writes its register one instruction later too
    a.function("late_mfc0");
    a.addiu(t0, zero, 9);
    a.mfc0(t0, 13);
    a.move(v0, t0);
    a.jr(ra);
    a.move(v1, t0);
}

static void geometry(Assembler& a) {
    // mtc2 a0, r1 ; ctc2 a1, r31 ; lwc2 r2, 0(a2) ; swc2 r1, 4(a2) ; rtps ; mfc2 t0, r2 ; (v0 = the old t0) ; cfc2 v1, r31
    a.function("geometry");
    a.addiu(t0, zero, 5);
    a.word(0x12u << 26 | 4u << 21 | unsigned(a0) << 16 | 1u << 11);
    a.word(0x12u << 26 | 6u << 21 | unsigned(a1) << 16 | 31u << 11);
    a.word(0x32u << 26 | unsigned(a2) << 21 | 2u << 16 | 0u);
    a.nop();
    a.word(0x3Au << 26 | unsigned(a2) << 21 | 1u << 16 | 4u);
    a.word(0x4A180001);
    a.word(0x12u << 26 | 0u << 21 | unsigned(t0) << 16 | 2u << 11);
    a.move(v0, t0);
    a.word(0x12u << 26 | 2u << 21 | unsigned(v1) << 16 | 31u << 11);
    a.sw(t0, 8, a2);
    a.jr(ra);
    a.nop();
}

static void time_and_waiting(Assembler& a) {
    // while (!*flag); return *flag; only the host can end it
    {
        auto loop = a.label();
        a.function("wait_flag");
        a.bind(loop);
        a.lw(v0, 0, a0);
        a.nop();
        a.beq(v0, zero, loop);
        a.nop();
        a.jr(ra);
        a.nop();
    }
    // for (;;); an interrupt handler goes on somewhere else
    {
        auto here = a.label();
        a.function("idle");
        a.bind(here);
        a.b(here);
        a.nop();
    }
    // Three instructions a turn, then two: 3n + 2 cycles
    {
        auto loop = a.label();
        a.function("turns");
        a.bind(loop);
        a.addiu(a0, a0, -1);
        a.bne(a0, zero, loop);
        a.nop();
        a.jr(ra);
        a.nop();
    }
    // 2 + 2 cycles for a0 != 0; 2 + 6 + 2 otherwise: a function pays for the way it took
    {
        auto end = a.label();
        a.function("uneven");
        a.bne(a0, zero, end);
        a.nop();
        for (int k = 0; k < 6; ++k) a.addiu(v0, v0, 1);
        a.bind(end);
        a.jr(ra);
        a.nop();
    }
    // A division costs what the processor takes for it: 36, and 3 for the rest.
    a.function("divides");
    a.divu(a0, a1);
    a.mflo(v0);
    a.jr(ra);
    a.nop();
}

static void addresses(Assembler& a) {
    // Constant addresses: a device register, main memory. The same through a pointer.
    a.function("poke");
    a.lui(t0, 0x1F80);
    a.sh(a0, 0x1074, t0);
    a.lw(v0, 0x1070, t0);
    a.jr(ra);
    a.nop();
    a.function("peek_halfword");                                         // int peek(const short* p)
    a.lh(v0, 0, a0);
    a.jr(ra);
    a.nop();
    a.function("bytes");                                                 // (signed)p[0] in v0, (unsigned)p[1] in v1, stores p[2] = p[0] + p[1]
    a.lb(v0, 0, a0);
    a.lbu(v1, 1, a0);
    a.nop();
    a.addu(t0, v0, v1);
    a.sb(t0, 2, a0);
    a.jr(ra);
    a.nop();
    // Goes on at its own label through the uncached view of the same memory: a jump into the middle of a function, at an address the code was not linked for.
    {
        auto uncached = a.label();
        a.function("through_the_other_view");
        a.la(t0, uncached);
        a.lui(t1, 0x2000);
        a.or_(t0, t0, t1);
        a.jr(t0);
        a.addiu(v0, zero, 1);
        a.bind(uncached);
        a.jr(ra);
        a.addiu(v0, v0, 1);
    }
}

static void host_and_overlays(Assembler& a) {
    // int with_host(int a, int b) { return host(a, b) + 1; }, and a jump to the host
    a.function("with_host");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.jal(kHostStub);
    a.nop();
    a.lw(ra, 20, sp);
    a.addiu(v0, v0, 1);
    a.jr(ra);
    a.addiu(sp, sp, 24);
    a.function("to_host");
    a.j(kHostStub);
    a.nop();
    // int in_overlay(int x): whichever of the two is in memory
    a.function("in_overlay");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.jal(kOverlay);
    a.nop();
    a.lw(ra, 20, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);
}

// A section of its own at an address that the other one has too. `twice`: calls a function that both have, at the same address and under the same name.
static void add_overlay(Program& p, const char* name, uint64_t key, int32_t amount, bool twice) {
    Assembler a(kOverlay);
    auto helper = a.label();
    a.function(twice ? "overlay_b" : "overlay_a");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.jal(helper);
    a.addiu(a0, a0, amount);
    a.lw(ra, 20, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);
    a.function("helper");
    a.bind(helper);
    a.jr(ra);
    if (twice) a.addu(v0, a0, a0); else a.move(v0, a0);
    Program part = a.program(p.profile, name);
    ProgramSection s = part.sections[0];
    s.name = name;
    s.key = key;
    const uint32_t index = uint32_t(p.sections.size());
    p.sections.push_back(s);
    for (ProgramSymbol symbol : part.symbols) { symbol.section = index; p.symbols.push_back(symbol); }
    for (ProgramRelocation r : part.relocations) { r.section = r.target_section = index; p.relocations.push_back(r); }
}

static int refused(const std::string& folder) {
    // A word that no R3000A has, reached by the program
    Assembler bad(0x80010000);
    bad.function("bad");
    bad.addu(v0, a0, a1);
    bad.word(0xFFFFFFFF);
    bad.jr(ra);
    bad.nop();
    // A branch in the slot of a branch
    Assembler twice(0x80010000);
    twice.function("twice");
    auto first = twice.label(), second = twice.label();
    twice.beq(a0, zero, first);
    twice.beq(a1, zero, second);
    twice.nop();
    twice.bind(first);
    twice.nop();
    twice.bind(second);
    twice.jr(ra);
    twice.nop();
    // Code that can be loaded anywhere, with checked returns
    Assembler loose(0);
    loose.function("loose");
    loose.jr(ra);
    loose.nop();
    Program moving = loose.program(Profile::r3000a, "moving");
    moving.sections[0].relocatable = true;
    int code = write_guest(folder, "bad", bad.program(Profile::r3000a, "bad"));
    code |= write_guest(folder, "twice", twice.program(Profile::r3000a, "twice"));
    code |= write_guest(folder, "moving", moving, "checked_returns = true");
    std::FILE* f = std::fopen((folder + "/missing.toml").c_str(), "wb");
    if (!f) return 1;
    std::fprintf(f, "[main]\nprogram = \"no_such_file.nmp\"\n");
    std::fclose(f);
    return code;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x80010000);
    basics(a);
    delay_slots(a);
    recorded_delay_slots(a, false);
    load_delays(a);
    division(a, true);
    unaligned(a, false);
    long_jump(a);
    system_calls(a);
    geometry(a);
    time_and_waiting(a);
    addresses(a);
    host_and_overlays(a);
    const uint32_t hooked = a.function("hooked");                        // the configuration puts a line of C++ before its second instruction
    a.addiu(v0, zero, 1);
    a.addiu(v0, v0, 2);
    a.jr(ra);
    a.nop();

    Program p = a.program(Profile::r3000a, "pipeline_r3000");
    p.imports.push_back({"test", "host \"add\"", 7, kHostStub});         // a name that has to be escaped
    add_overlay(p, "ovl_a", 1, 100, false);
    add_overlay(p, "ovl_b", 2, 1000, true);
    const std::string settings = "runtime_header = \"mips/pipeline_mirrored.h\"\nprefix = \"r3k_\"\nfiles = 2\nchecked_returns = true\ncheckpoints = true\nanalysis = \"analysis.toml\"\n"
                                 "[[hook]]\naddress = " + hex(hooked + 4) + "\ntext = \"set32(ctx.r[2], lo32(ctx.r[2]) * 10);   // seen by the instruction after it\"\n";
    const int code = write_guest(argv[1], "pipeline_r3000", p, settings);
    return code ? code : refused(argv[1]);
}
