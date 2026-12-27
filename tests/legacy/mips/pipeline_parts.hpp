// Guest functions that the pipeline tests of several processors share, each appended to an Assembler. pipeline_checks.hpp calls them and knows what they must give.
//
// delay_slots, load_delays, division: the programs of ps2autotests written again with this assembler (tests/cpu/ee/branchdelay.cpp, tests/cpu/iop/{branchdelay,lsudelay,hilodelay,muldiv}.c, commit 97469ffb;
// ISC, copyright (c) 2014 ps2autotests project contributors; src/legacy/mips/licenses/unknownbrackets__ps2autotests.txt), because the console's answers to exactly these are on record there.
#pragma once

#include "mips/asm/assembler.hpp"

namespace nue::legacy::mips::test {

// ---------------------------------------------------------------------------------------------------- arithmetic, calls, loops
inline void basics(Assembler& a) {
    // int sum(const int* values, int count): the addition sits in the delay slot of the loop
    a.function("sum");
    {
        auto loop = a.label();
        a.addu(v0, zero, zero);
        a.bind(loop);
        a.lw(t0, 0, a0);
        a.addiu(a1, a1, -1);
        a.addiu(a0, a0, 4);
        a.bne(a1, zero, loop);
        a.addu(v0, v0, t0);
        a.jr(ra);
        a.nop();
    }
    // int add3(int a, int b) { return a + b + 3; }
    auto add3 = a.label();
    a.function("add3");
    a.bind(add3);
    a.addu(v0, a0, a1);
    a.jr(ra);
    a.addiu(v0, v0, 3);
    // int chain(int a, int b) { return add3(add3(a, b), b); }: b lives in s0 across the first call
    a.function("chain");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.sw(s0, 16, sp);
    a.jal(add3);
    a.move(s0, a1);
    a.move(a0, v0);
    a.jal(add3);
    a.move(a1, s0);
    a.lw(ra, 20, sp);
    a.lw(s0, 16, sp);
    a.jr(ra);
    a.addiu(sp, sp, 24);
    // unsigned triangle(unsigned n) { return n < 2 ? 1 : triangle(n - 1) + n; }
    {
        auto self = a.label(), more = a.label();
        a.function("triangle");
        a.bind(self);
        a.sltiu(t0, a0, 2);
        a.beq(t0, zero, more);
        a.addiu(sp, sp, -24);
        a.addiu(v0, zero, 1);
        a.jr(ra);
        a.addiu(sp, sp, 24);
        a.bind(more);
        a.sw(ra, 20, sp);
        a.sw(a0, 16, sp);
        a.jal(self);
        a.addiu(a0, a0, -1);
        a.lw(t0, 16, sp);
        a.lw(ra, 20, sp);
        a.addu(v0, v0, t0);
        a.jr(ra);
        a.addiu(sp, sp, 24);
    }
    // int apply(int (*f)(int, int), int a, int b): through a pointer, with the arguments moved in the slot
    a.function("apply");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.move(t9, a0);
    a.move(a0, a1);
    a.jalr(t9);
    a.move(a1, a2);
    a.lw(ra, 20, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);
    // int tail(int a, int b) { return add3(a + 1, b); }: a jump to another function
    a.function("tail");
    a.j(add3);
    a.addiu(a0, a0, 1);
    // int leap(int (*f)(int, int), int a, int b) { return f(a, b); }: the same through a register that the slot overwrites
    a.function("leap");
    a.move(t0, a1);
    a.move(t1, a0);
    a.move(a1, a2);
    a.move(a0, t0);
    a.jr(t1);
    a.addiu(t1, zero, 0);
    // int hop(int (*f)(int, int), int a, int b): once more, with the jalr that keeps no way back
    a.function("hop");
    a.move(t1, a0);
    a.move(a0, a1);
    a.jalr(t1, zero);
    a.move(a1, a2);
    // int home_by_another_way(int a) { return add3(a, a); }: the way back is kept in a register that is not ra, and taken from there
    a.function("home_by_another_way");
    a.move(t3, ra);
    a.jal(add3);
    a.move(a1, a0);
    a.jr(t3);
    a.nop();
    // int first(int a) { return second(a + 10); }: no jump at all, control runs on into the next function
    a.function("first");
    a.addiu(a0, a0, 10);
    a.function("second");
    a.jr(ra);
    a.sll(v0, a0, 1);
    // Two functions that only jump to each other, a0 times. As calls they would need a stack for each turn.
    {
        auto ping = a.label(), pong = a.label(), over = a.label();
        a.function("ping");
        a.bind(ping);
        a.beq(a0, zero, over);
        a.addiu(a0, a0, -1);
        a.j(pong);
        a.addiu(v0, v0, 1);
        a.bind(over);
        a.jr(ra);
        a.nop();
        a.function("pong");
        a.bind(pong);
        a.j(ping);
        a.addiu(v0, v0, 1);
    }
    // int pick(unsigned n) { switch (n) { case 0: return 10; case 1: return 21; case 2: goto the first; case 3: return 43; default: return -1; } }
    {
        auto table = a.label(), other = a.label(), one = a.label(), two = a.label(), three = a.label();
        a.function("pick");
        a.sltiu(t0, a0, 4);
        a.beq(t0, zero, other);
        a.sll(t0, a0, 2);
        a.lui_high(t1, table);
        a.addu(t1, t1, t0);
        a.lw_low(t2, table, t1);
        a.nop();
        a.jr(t2);
        a.addiu(v0, zero, 1);
        a.bind(one);
        a.jr(ra);
        a.addiu(v0, v0, 9);
        a.bind(two);
        a.jr(ra);
        a.addiu(v0, v0, 20);
        a.bind(three);
        a.jr(ra);
        a.addiu(v0, v0, 42);
        a.bind(other);
        a.jr(ra);
        a.addiu(v0, zero, -1);
        a.end_function();
        a.bind(table);
        a.pointer(one);
        a.pointer(two);
        a.pointer(one);
        a.pointer(three);
    }
}

// ---------------------------------------------------------------------------------------------------- what the delay slot sees and changes
inline void delay_slots(Assembler& a) {
    // The slot changes the register that the branch compares: 10 when a0 was 0, 20 otherwise, and a0 + 1 in v1.
    {
        auto was_zero = a.label();
        a.function("slot_changes_condition");
        a.beq(a0, zero, was_zero);
        a.addiu(a0, a0, 1);
        a.move(v1, a0);
        a.jr(ra);
        a.addiu(v0, zero, 20);
        a.bind(was_zero);
        a.move(v1, a0);
        a.jr(ra);
        a.addiu(v0, zero, 10);
    }
    // The slot of a branch is the target of another one. v0 starts at 1: a0 == 0 gives 106, anything else 6.
    {
        auto in_slot = a.label(), end = a.label();
        a.function("slot_is_a_label");
        a.addiu(v0, zero, 1);
        a.beq(a0, zero, in_slot);
        a.nop();
        a.b(end);
        a.bind(in_slot);
        a.addiu(v0, v0, 5);
        a.addiu(v0, v0, 100);
        a.bind(end);
        a.jr(ra);
        a.nop();
    }
    // The slot reads ra, which holds the address after the slot already: three instructions from the start of the function. `bal` to the instruction after its slot, to learn where the code is: the same.
    {
        auto leaf = a.label();
        a.function("leaf");
        a.bind(leaf);
        a.jr(ra);
        a.nop();
        a.function("slot_reads_ra");
        a.move(t2, ra);
        a.jal(leaf);
        a.move(v0, ra);
        a.move(ra, t2);
        a.jr(ra);
        a.nop();
        a.function("where_am_i");
        a.move(t2, ra);
        auto next = a.label();
        a.bgezal(zero, next);
        a.nop();
        a.bind(next);
        a.move(v0, ra);
        a.move(ra, t2);
        a.jr(ra);
        a.nop();
    }
    // Not taken, and ra is written all the same.
    {
        auto elsewhere = a.label();
        a.function("elsewhere");
        a.bind(elsewhere);
        a.jr(ra);
        a.addiu(v1, zero, 99);
        a.function("link_not_taken");
        a.move(t2, ra);
        a.addiu(v1, zero, 1);
        a.bltzal(zero, elsewhere);
        a.nop();
        a.move(v0, ra);
        a.addiu(t0, zero, 1);
        a.bltzal(t0, elsewhere);
        a.nop();
        a.subu(v0, ra, v0);
        a.move(ra, t2);
        a.jr(ra);
        a.nop();
    }
}

// The programs of branchdelay. A linking jump goes to a second place of the same program, which looks at ra. `likely`: the processor has bltzall and bgezall.
inline void recorded_delay_slots(Assembler& a, bool likely) {
    const auto program = [&](const char* name, auto&& before, auto&& jump, auto&& slot, auto&& at_target) {
        auto target = a.label(), skip = a.label();
        a.function(name);
        a.addiu(v0, zero, -1);
        a.move(t2, ra);
        before(target);
        jump(target);
        slot();
        a.addiu(v0, zero, 1);
        a.b(skip);
        a.nop();
        a.bind(target);
        at_target();
        a.bind(skip);
        a.move(ra, t2);
        a.jr(ra);
        a.nop();
    };
    using L = Assembler::Label;
    const auto nothing = [&](L) { a.nop(); };
    const auto two_in_ra = [&] { a.addiu(ra, zero, 2); };
    const auto look_at_ra = [&] { a.move(v0, ra); };
    const auto two = [&] { a.addiu(v0, zero, 2); };
    program("jal_order", nothing, [&](L t) { a.jal(t); }, two_in_ra, look_at_ra);
    program("jalr_order", [&](L t) { a.la(t0, t); }, [&](L) { a.jalr(t0); }, two_in_ra, look_at_ra);
    program("jalr_same", [&](L t) { a.la(t0, t); }, [&](L) { a.jalr(t0, t0); }, [&] { a.nop(); }, two);
    program("jalr_clobber", [&](L t) { a.la(t0, t); }, [&](L) { a.jalr(t0); }, [&] { a.ori(t0, zero, 5); }, two);
    program("bltzal_order", [&](L) { a.addiu(t0, zero, -1); }, [&](L t) { a.bltzal(t0, t); }, two_in_ra, look_at_ra);
    program("bgezal_order", [&](L) { a.addiu(t0, zero, 0); }, [&](L t) { a.bgezal(t0, t); }, two_in_ra, look_at_ra);
    if (likely) {
        program("bltzall_order", [&](L) { a.addiu(t0, zero, -1); }, [&](L t) { a.branch(0x01, t0, Reg(0x12), t); }, two_in_ra, look_at_ra);
        program("bgezall_order", [&](L) { a.addiu(t0, zero, 0); }, [&](L t) { a.branch(0x01, t0, Reg(0x13), t); }, two_in_ra, look_at_ra);
    }
    // jalr $v0, $t1: the link goes to v0, and the slot of the second one overwrites it
    for (const bool overwrites : {false, true}) {
        auto target = a.label();
        a.function(overwrites ? "jalr_other_order" : "jalr_other");
        a.addiu(v0, zero, -1);
        a.move(t2, ra);
        a.la(t1, target);
        a.jalr(t1, v0);
        if (overwrites) a.addiu(v0, zero, 1); else a.nop();
        a.bind(target);
        a.move(ra, t2);
        a.jr(ra);
        a.nop();
    }
}

// ---------------------------------------------------------------------------------------------------- the load delay of the R3000A. a0: where the word 0x13371337 is
inline void load_delays(Assembler& a) {
    const auto start = [&](const char* name) { a.function(name); a.li(t0, 0x11223344); };
    const auto load = [&](bool byte) { if (byte) a.lb(t0, 0, a0); else a.lw(t0, 0, a0); };
    for (const bool byte : {true, false}) {
        start(byte ? "lb_0" : "lw_0");                                   // the next instruction writes the register: the load is lost
        load(byte);
        a.ori(t0, zero, 0);
        a.or_(v0, zero, t0);
        a.jr(ra);
        a.nop();
        start(byte ? "lb_1" : "lw_1");                                   // reads it
        load(byte);
        a.or_(v0, zero, t0);
        a.jr(ra);
        a.nop();
        start(byte ? "lb_2" : "lw_2");                                   // reads it one later
        load(byte);
        a.nop();
        a.or_(v0, zero, t0);
        a.jr(ra);
        a.nop();
    }
    // The branch right after the load compares the old value: 2.
    {
        auto equal = a.label(), done = a.label();
        start("lw_branch");
        a.ori(t1, t0, 0);
        a.lw(t0, 0, a0);
        a.beq(t0, t1, equal);
        a.nop();
        a.ori(v0, zero, 1);
        a.b(done);
        a.nop();
        a.bind(equal);
        a.ori(v0, zero, 2);
        a.bind(done);
        a.jr(ra);
        a.nop();
    }
    // From here on the reference is the description in psx-spx and ares, not a record.
    // Two loads of one register: the first is lost, and the instruction after them still finds what was there before. v0: 0x11223344, v1: the second word.
    start("two_loads");
    a.lw(t0, 0, a0);
    a.lw(t0, 4, a0);
    a.move(v0, t0);
    a.jr(ra);
    a.move(v1, t0);
    // The base of the second load is the register that the first one has not written yet: reads the word at a1.
    a.function("late_base");
    a.move(t0, a1);
    a.lw(t0, 0, a0);
    a.lw(v0, 0, t0);
    a.jr(ra);
    a.nop();
    // Two registers late one after the other. v0: the word at a0 plus 7, v1: the word at address 0
    a.function("two_registers");
    a.addiu(t0, zero, 100);
    a.addiu(t1, zero, 7);
    a.lw(t0, 0, a0);
    a.lw(t1, -100, t0);                                                  // the base is t0 before the load: address 0, where the test puts a word
    a.addu(v0, t0, t1);                                                  // the new t0, the old t1
    a.jr(ra);
    a.move(v1, t1);
    // The return address is loaded and used at once: the old one is used.
    a.function("late_return");
    a.lw(ra, 0, a0);
    a.jr(ra);
    a.addiu(v0, zero, 77);
    // lwr takes the value that lwl left on its way, and the instruction after both reads what was there before them. v0: old, v1: the unaligned word at a0
    start("late_pair");
    a.lwl(t0, 3, a0);
    a.lwr(t0, 0, a0);
    a.move(v0, t0);
    a.jr(ra);
    a.move(v1, t0);
    // The instruction after the load is a label. From above (a1 == 0) it reads the old value, from the branch the register as it is; the loaded word arrives one later.
    {
        auto here = a.label();
        a.function("late_at_a_label");
        a.addiu(t0, zero, 1);
        a.bne(a1, zero, here);
        a.nop();
        a.lw(t0, 0, a0);
        a.bind(here);
        a.addiu(v0, t0, 10);
        a.jr(ra);
        a.move(v1, t0);
    }
    // The load is in the delay slot, and both ways begin with an instruction that reads the register. Taken (a1 != 0): v0 = old * 2, v1 = new * 2. Not taken: v0 = old, v1 = new.
    {
        auto taken = a.label();
        a.function("load_in_slot");
        a.addiu(t0, zero, 21);
        a.bne(a1, zero, taken);
        a.lw(t0, 0, a0);
        a.move(v0, t0);
        a.jr(ra);
        a.move(v1, t0);
        a.bind(taken);
        a.addu(v0, t0, t0);
        a.jr(ra);
        a.addu(v1, t0, t0);
    }
    // A loop whose first instruction reads what the slot of its branch loads: every turn adds the word of the turn before the last one. a0: words, a1: turns
    {
        auto loop = a.label();
        a.function("load_in_loop");
        a.addiu(t0, zero, 1000);
        a.addiu(v0, zero, 0);
        a.bind(loop);
        a.addu(v0, v0, t0);
        a.addiu(a0, a0, 4);
        a.addiu(a1, a1, -1);
        a.bne(a1, zero, loop);
        a.lw(t0, -4, a0);
        a.jr(ra);
        a.nop();
    }
    // A loop of two instructions that waits for its own load: the branch is the instruction that reads the register. Counts nothing: ends when the word at a0 is not a1, with t0 in v0.
    {
        auto loop = a.label();
        a.function("load_and_branch");
        a.move(t0, a1);
        a.bind(loop);
        a.beq(t0, a1, loop);
        a.lw(t0, 0, a0);
        a.nop();
        a.jr(ra);
        a.move(v0, t0);
    }
}

// ---------------------------------------------------------------------------------------------------- multiplication and division: lo in v0, hi in v1
inline void division(Assembler& a, bool multiply) {
    a.function("div");
    a.div(a0, a1);
    a.mflo(v0);
    a.jr(ra);
    a.mfhi(v1);
    a.function("divu");
    a.divu(a0, a1);
    a.mflo(v0);
    a.jr(ra);
    a.mfhi(v1);
    if (multiply) {
        a.function("mult");
        a.mult(a0, a1);
        a.mflo(v0);
        a.jr(ra);
        a.mfhi(v1);
        a.function("multu");
        a.multu(a0, a1);
        a.mflo(v0);
        a.jr(ra);
        a.mfhi(v1);
    }
    // hi and lo are ordinary registers
    a.function("move_hi_lo");
    a.mthi(a0);
    a.mtlo(a1);
    a.mfhi(v0);
    a.jr(ra);
    a.mflo(v1);
}

// ---------------------------------------------------------------------------------------------------- lwl, lwr, swl, swr
inline void unaligned(Assembler& a, bool big_endian) {
    const int32_t left = big_endian ? 0 : 3, right = big_endian ? 3 : 0;
    a.function("load_unaligned");                                        // unsigned load(const void* p)
    a.lwl(v0, left, a0);
    a.lwr(v0, right, a0);
    a.jr(ra);
    a.nop();
    a.function("store_unaligned");                                       // void store(void* p, unsigned value)
    a.swl(a1, left, a0);
    a.jr(ra);
    a.swr(a1, right, a0);
    a.function("only_lwl");                                              // unsigned only(const void* p, unsigned before)
    a.move(v0, a1);
    a.lwl(v0, 0, a0);
    a.jr(ra);
    a.nop();
    a.function("only_lwr");
    a.move(v0, a1);
    a.lwr(v0, 0, a0);
    a.jr(ra);
    a.nop();
}

// ---------------------------------------------------------------------------------------------------- what goes to the host: system calls, break, overflow
inline void calls_to_the_host(Assembler& a) {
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
}

// ---------------------------------------------------------------------------------------------------- ll and sc: VR4300, Allegrex
// int increment(int* p): once with nothing between ll and sc, once with a system call between them, during which the host may take the link away. Returns what sc says.
inline void linked(Assembler& a) {
    for (const bool interrupted : {false, true}) {
        a.function(interrupted ? "increment_interrupted" : "increment");
        a.op_i(0x30, a0, t0, 0);
        if (interrupted) a.syscall(1);
        a.addiu(t0, t0, 1);
        a.op_i(0x38, a0, t0, 0);
        a.jr(ra);
        a.move(v0, t0);
    }
}

// ---------------------------------------------------------------------------------------------------- the trap instructions: MIPS II and later
// Each compares a0 with a1, or with -5, and v0 is 1 afterwards. trap_teq carries the code that a compiler gives it for a division by zero.
struct TrapForm { const char* name; unsigned function; bool number; };
inline constexpr TrapForm kTraps[] = {{"trap_tge", 0x30, false}, {"trap_tgeu", 0x31, false}, {"trap_tlt", 0x32, false}, {"trap_tltu", 0x33, false}, {"trap_teq", 0x34, false}, {"trap_tne", 0x36, false},
                                      {"trap_tgei", 0x08, true}, {"trap_tgeiu", 0x09, true}, {"trap_tlti", 0x0A, true}, {"trap_tltiu", 0x0B, true}, {"trap_teqi", 0x0C, true}, {"trap_tnei", 0x0E, true}};
inline void traps(Assembler& a) {
    for (const TrapForm& t : kTraps) {
        a.function(t.name);
        if (t.number) a.op_i(0x01, a0, Reg(t.function), -5);
        else a.word(unsigned(a0) << 21 | unsigned(a1) << 16 | (t.function == 0x34 ? 7u << 6 : 0u) | t.function);
        a.jr(ra);
        a.addiu(v0, zero, 1);
    }
}

// ---------------------------------------------------------------------------------------------------- a function that is left without returning
// setjmp and longjmp as a C library has them, over a buffer { ra, sp, s0 } at a0.
inline void long_jump(Assembler& a) {
    auto set = a.label(), leap = a.label(), deep = a.label();
    a.function("set_jump");
    a.bind(set);
    a.sw(ra, 0, a0);
    a.sw(sp, 4, a0);
    a.sw(s0, 8, a0);
    a.jr(ra);
    a.move(v0, zero);
    a.function("long_jump");
    a.bind(leap);
    a.lw(ra, 0, a0);
    a.lw(sp, 4, a0);
    a.lw(s0, 8, a0);
    a.jr(ra);
    a.move(v0, a1);
    // void deep(buffer, n): calls itself until n is 0, then leaves all of them at once with 42. Counts the ways back it takes in s1: none.
    {
        auto more = a.label();
        a.function("deep");
        a.bind(deep);
        a.addiu(sp, sp, -24);
        a.sw(ra, 20, sp);
        a.bne(a1, zero, more);
        a.nop();
        a.jal(leap);
        a.addiu(a1, zero, 42);
        a.addiu(s1, s1, 1000);                                           // never reached
        a.bind(more);
        a.jal(deep);
        a.addiu(a1, a1, -1);
        a.addiu(s1, s1, 1);                                              // never reached either
        a.lw(ra, 20, sp);
        a.nop();
        a.jr(ra);
        a.addiu(sp, sp, 24);
    }
    // The way back in a register, in a form that nobody follows: only at run time it turns out that the jump is a return.
    a.function("home_in_disguise");                                      // int home_in_disguise(int a) { return a + 1; }
    a.nor(t3, ra, zero);
    a.addiu(v0, a0, 1);
    a.nor(t3, t3, zero);
    a.jr(t3);
    a.nop();
    // int guarded(buffer, n) { s0 = 5; if (r = setjmp(buffer)) return r + s0; s0 = 6 (kept by nobody); deep(buffer, n); }
    {
        auto back = a.label();
        a.function("guarded");
        a.addiu(sp, sp, -32);
        a.sw(ra, 28, sp);
        a.sw(s0, 24, sp);
        a.sw(a0, 20, sp);
        a.sw(a1, 16, sp);
        a.jal(set);
        a.addiu(s0, zero, 5);
        a.bne(v0, zero, back);
        a.nop();
        a.lw(a0, 20, sp);
        a.lw(a1, 16, sp);
        a.jal(deep);
        a.addiu(s0, zero, 6);
        a.addiu(v0, zero, -1);                                           // never reached
        a.bind(back);
        a.addu(v0, v0, s0);
        a.lw(ra, 28, sp);
        a.lw(s0, 24, sp);
        a.jr(ra);
        a.addiu(sp, sp, 32);
    }
}

}  // namespace nue::legacy::mips::test
