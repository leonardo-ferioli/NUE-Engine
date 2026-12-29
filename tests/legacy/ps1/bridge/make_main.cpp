// The guest of the bridge's tests: a program for the PlayStation's processor whose functions the tests call by name (bridge_support.hpp). It keeps its data from 0x80020000 on: how many interrupts it had (+0),
// the same number as a flag (+4), which ones the last time (+8), and what `critical` saw (+16, +20).
#include "mips/asm/assembler.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static constexpr uint32_t kOverlay = 0x80100000;

static void turns(Assembler& a, Reg counter, int32_t n) {                    // 3n + 1 cycles, a checkpoint each turn
    a.addiu(counter, zero, n);
    auto again = a.bound();
    a.addiu(counter, counter, -1);
    a.bne(counter, zero, again);
    a.nop();
}
static void count_and_return(Assembler& a) {                                 // return how many interrupts there were
    a.lui(t1, 0x8002);
    a.lw(v0, 0, t1);
    a.jr(ra);
    a.nop();
}

static void memory(Assembler& a) {
    a.function("poke");                                                      // void poke(unsigned* p, unsigned v)
    a.sw(a1, 0, a0);
    a.jr(ra);
    a.nop();
    a.function("peek");                                                      // unsigned peek(const unsigned* p)
    a.lw(v0, 0, a0);
    a.jr(ra);
    a.nop();
    // Through a pointer that may be anything: one, two and four bytes
    a.function("store_all");                                                 // void store_all(void* p, unsigned v)
    a.sb(a1, 0, a0);
    a.sh(a1, 2, a0);
    a.sw(a1, 4, a0);
    a.jr(ra);
    a.nop();
    a.function("load_all");                                                  // v0 = signed byte, v1 = halfword, t0 = word
    a.lb(v0, 0, a0);
    a.lhu(v1, 2, a0);
    a.lw(t0, 4, a0);
    a.jr(ra);
    a.nop();
    // Registers at addresses that stand in the code, in three views of the address space, and the one that has a single address
    a.function("store_known");
    a.lui(t0, 0x1F80);
    a.sb(a0, 0x1800, t0);
    a.lui(t1, 0xBF80);
    a.sh(a0, 0x1DAA, t1);
    a.lui(t2, 0x9F80);
    a.sw(a0, 0x1814, t2);
    a.lui(t3, 0xFFFE);
    a.sw(a0, 0x0130, t3);
    a.jr(ra);
    a.nop();
}

static void interrupts(Assembler& a) {
    // The handler that the test's kernel calls. It acknowledges what is pending and leaves no register as it was: putting them back is the kernel's work.
    a.function("on_interrupt");
    a.lui(t0, 0x1F80);
    a.lw(t1, 0x1070, t0);
    a.lw(t2, 0x1074, t0);
    a.nop();
    a.and_(t1, t1, t2);
    a.nor(t3, t1, zero);
    a.sw(t3, 0x1070, t0);
    a.lui(t4, 0x8002);
    a.lw(t5, 0, t4);
    a.sw(t1, 8, t4);
    a.addiu(t5, t5, 1);
    a.sw(t5, 0, t4);
    a.sw(t5, 4, t4);
    for (unsigned r = 1; r < 31; ++r) if (r != sp) a.addiu(Reg(r), zero, -int32_t(r));
    a.mthi(t0);
    a.mtlo(t1);
    a.jr(ra);
    a.nop();
    // while (!*flag); return *flag;
    a.function("wait_flag");
    auto wait = a.bound();
    a.lw(v0, 0, a0);
    a.nop();
    a.beq(v0, zero, wait);
    a.nop();
    a.jr(ra);
    a.nop();
    // Turns the interrupt of the graphics processor on, gives the device a command, waits for one more interrupt, and returns the device's answer.
    a.function("command_and_wait");
    a.lui(t0, 0x1F80);
    a.lui(t1, 0x8002);
    a.lhu(t2, 0x1074, t0);
    a.lw(t3, 0, t1);
    a.ori(t2, t2, 2);
    a.sh(t2, 0x1074, t0);
    a.sw(a0, 0x1810, t0);
    auto still = a.bound();
    a.lw(t4, 0, t1);
    a.nop();
    a.beq(t4, t3, still);
    a.nop();
    a.lw(v0, 0x1810, t0);
    a.jr(ra);
    a.nop();
    // Interrupts off (syscall 1), some time, on again (syscall 2), a little time. What was counted at the end of both.
    a.function("critical");
    a.addiu(a0, zero, 1);
    a.syscall();
    turns(a, t0, 200);
    a.lui(t1, 0x8002);
    a.lw(t2, 0, t1);
    a.nop();
    a.sw(t2, 16, t1);
    a.addiu(a0, zero, 2);
    a.syscall();
    turns(a, t0, 4);
    a.lw(t2, 0, t1);
    a.nop();
    a.sw(t2, 20, t1);
    a.jr(ra);
    a.nop();
    // What may let a waiting interrupt through, then four turns of a loop
    a.function("with_mask");
    a.lui(t0, 0x1F80);
    a.sh(a0, 0x1074, t0);
    turns(a, t0, 4);
    count_and_return(a);
    a.function("with_status");
    a.mtc0(a0, 12);
    turns(a, t0, 4);
    count_and_return(a);
    a.function("with_rfe");
    a.word(0x42000010);
    turns(a, t0, 4);
    count_and_return(a);
    a.function("breaks");
    a.addiu(v0, zero, 1);
    a.break_(7);
    a.addiu(v0, v0, 1);
    a.jr(ra);
    a.nop();
}

static void coprocessor(Assembler& a) {
    a.function("debug_registers");                                           // unsigned debug_registers(unsigned, unsigned): what was written to two of them, in v0 and v1
    a.mtc0(a0, 3);
    a.mtc0(a1, 5);
    a.nop();
    a.mfc0(v0, 3);
    a.mfc0(v1, 5);
    a.jr(ra);
    a.nop();
    a.function("cause_and_id");
    a.mfc0(v0, 13);
    a.mfc0(v1, 15);
    a.jr(ra);
    a.nop();
    // Empties the instruction cache as the kernel does it: stores of zero to its 4 KiB while it is isolated. Returns the word at 0 as it looks then.
    a.function("flush_by_hand");
    a.mfc0(t0, 12);
    a.lui(t1, 1);
    a.mtc0(t1, 12);
    a.nop();
    a.move(t2, zero);
    a.addiu(t3, zero, 0x1000);
    auto line = a.bound();
    a.sw(zero, 0, t2);
    a.addiu(t2, t2, 4);
    a.bne(t2, t3, line);
    a.nop();
    a.lw(v0, 0, zero);
    a.nop();
    a.mtc0(zero, 12);
    a.nop();
    a.mtc0(t0, 12);
    a.jr(ra);
    a.nop();
}

static void calls(Assembler& a) {
    // int call_through(int (*f)(), int n): v0 is 7 before the call
    a.function("call_through");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.jalr(a0);
    a.addiu(v0, zero, 7);
    a.lw(ra, 20, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);
    // 100 + n; from its second instruction on, v0 + n
    a.function("later");
    a.addiu(v0, zero, 100);
    auto more = a.bound();
    a.addiu(v0, v0, 1);
    a.addiu(a1, a1, -1);
    a.bne(a1, zero, more);
    a.nop();
    a.jr(ra);
    a.nop();
    // int in_overlay(int x): whichever overlay is in memory
    a.function("in_overlay");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.jal(kOverlay);
    a.nop();
    a.lw(ra, 20, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);
    // int swap_and_call(int x, const unsigned* from, int bytes, int flush): loads an overlay as a game does, and calls it. flush: A(44h) of the kernel, FlushCache
    {
        auto copy = a.label(), run = a.label();
        a.function("swap_and_call");
        a.addiu(sp, sp, -40);
        a.sw(ra, 36, sp);
        a.sw(a0, 32, sp);
        a.lui(t0, kOverlay >> 16);
        a.bind(copy);
        a.lw(t1, 0, a1);
        a.addiu(a1, a1, 4);
        a.addiu(a2, a2, -4);
        a.sw(t1, 0, t0);
        a.bne(a2, zero, copy);
        a.addiu(t0, t0, 4);
        a.beq(a3, zero, run);
        a.nop();
        a.addiu(t2, zero, 0xA0);
        a.jalr(t2);
        a.addiu(t1, zero, 0x44);
        a.bind(run);
        a.lw(a0, 32, sp);
        a.jal(kOverlay);
        a.nop();
        a.lw(ra, 36, sp);
        a.nop();
        a.jr(ra);
        a.addiu(sp, sp, 40);
    }
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x80010000);
    memory(a);
    interrupts(a);
    coprocessor(a);
    calls(a);
    return write_guest(argv[1], "ps1_bridge_main", a.program(Profile::r3000a, "bridge_main"), "runtime_header = \"nue_legacy/ps1/bridge/recomp.h\"\nprefix = \"main_\"\nchecked_returns = true\ncheckpoints = true");
}
