// The programs of the pipeline tests, one function for each subject. The instructions are the same for both processors; what only one of them has says so.
#pragma once

#include "asm/assembler.hpp"
#include "pipeline_memory.hpp"

namespace nue::legacy::sh::test {

// The first guest: sums, calls, a jump table, a jump into a delay slot, a return whose slot loads PR. Its 108 bytes were assembled by hand once (test_pipeline.hpp has them).
inline void first_guest(Assembler& a) {
    a.function("sum");                                             // int sum(const int* p, int n)
    a.mov(0, r0);
    const auto loop = a.bound();
    a.load_inc(32, r4, r1); a.dt(r5); a.bf_s(loop); a.add(r1, r0);
    a.rts(); a.nop();

    const auto twice = a.bound();
    a.function("twice");
    a.rts(); a.add(r4, r4);

    a.function("calls");                                           // the slot changes the register that the call has read already
    a.push_pr(); a.literal(twice, r1); a.jsr(r1); a.mov(0, r1);
    a.mov(r4, r0); a.add(r1, r0); a.pop_pr(); a.rts(); a.nop();
    a.pool();

    a.function("pick");                                            // switch (v) { case 0: return 10; case 1: return 20; case 2: return 30; default: return -1; }
    const auto other = a.label(), table = a.label(), c0 = a.label(), c1 = a.label(), c2 = a.label();
    a.mov(3, r1); a.cmp_hs(r1, r4); a.bt(other); a.mov(r4, r0); a.shll(r0); a.mov(r0, r1); a.mova(table); a.load_r0(16, r1, r0); a.braf(r0); a.nop();
    a.bind(table);
    const uint32_t from = a.here();
    a.distance(c0, from); a.distance(c1, from); a.distance(c2, from);
    a.bind(c0); a.rts(); a.mov(10, r0);
    a.bind(c1); a.rts(); a.mov(20, r0);
    a.bind(c2); a.rts(); a.mov(30, r0);
    a.bind(other); a.rts(); a.mov(-1, r0);

    a.function("intoslot");                                        // the slot of the `bra` is also where the `bf` goes
    const auto t1 = a.label(), t2 = a.label();
    a.cmp_eq(0); a.bf(t1); a.bra(t2);
    a.bind(t1); a.add(1, r4); a.add(16, r4);
    a.bind(t2); a.rts(); a.mov(r4, r0);

    a.function("latch");                                           // PR is loaded in the slot: too late for this return
    a.literal(0x12345678u, r0); a.push(r0); a.rts(); a.pop_pr();
    a.pool();
}

// Every delayed instruction with a slot that changes what the jump has read, or that sees what the jump has written.
inline void slots_guest(Assembler& a, Profile p) {
    const auto leaf = a.label();
    a.function("bts");                                             // (v): r0 = 1 when v is 0, 2 otherwise; r1 = T behind the slot
    const auto l1 = a.label();
    a.tst(r4, r4); a.mov(1, r0); a.bt_s(l1); a.op(Op::clrt); a.add(1, r0);
    a.bind(l1); a.rts(); a.op(Op::movt, r1);
    a.function("bfs");
    const auto l2 = a.label();
    a.tst(r4, r4); a.mov(1, r0); a.bf_s(l2); a.op(Op::sett); a.add(1, r0);
    a.bind(l2); a.rts(); a.op(Op::movt, r1);

    a.bind(leaf);
    a.function("leaf");
    a.rts(); a.mov(7, r0);
    a.function("bsr_slot");                                        // r1 = the return address, from the slot
    a.push_pr(); a.bsr(leaf); a.op(Op::sts_pr, r1); a.pop_pr(); a.rts(); a.nop();
    a.function("jsr_slot");
    a.push_pr(); a.literal(leaf, r1); a.jsr(r1); a.op(Op::sts_pr, r1); a.pop_pr(); a.rts(); a.nop();
    a.function("bsrf_slot");
    a.push_pr(); a.literal(a.address_of(leaf) - (a.here() + 6), r1); a.op(Op::bsrf, 0, r1); a.mov(0, r1); a.pop_pr(); a.rts(); a.nop();
    a.function("braf_slot");
    a.literal(4u, r1); a.braf(r1); a.mov(0, r1); a.rts(); a.mov(1, r0); a.rts(); a.mov(2, r0);
    a.function("jmp_slot");
    a.literal(leaf, r1); a.jmp(r1); a.mov(0, r1);
    a.pool();
    a.function("jump_to");                                         // (_, f): goes on at f
    a.jmp(r5); a.mov(0, r5);
    a.function("call");                                            // (v, f): f(v)
    a.push_pr(); a.jsr(r5); a.mov(0, r5); a.pop_pr(); a.rts(); a.nop();
    a.function("spread");                                          // (_, n): nobody can say where the `braf` goes. size: set by the maker
    a.braf(r5); a.nop(); a.rts(); a.mov(1, r0); a.rts(); a.mov(2, r0); a.rts(); a.mov(3, r0);

    a.function("falls");                                           // runs into the next function
    a.add(1, r4);
    a.function("behind_falls");
    a.rts(); a.mov(r4, r0);
    const auto before = a.bound();                                 // code of `early` that lies before it
    a.rts(); a.mov(r4, r0);
    a.function("early");
    a.add(3, r4); a.bra(before); a.nop();

    const auto hand = a.label();
    a.function("by_hand");                                         // (n): calls a function that returns with a `jmp`, n times
    a.push_pr(); a.mov(0, r0);
    const auto again = a.bound();
    a.bsr(hand); a.nop(); a.dt(r4); a.bf(again);
    a.pop_pr(); a.rts(); a.nop();
    a.bind(hand);
    a.function("hand");
    a.op(Op::sts_pr, r1); a.jmp(r1); a.add(1, r0);

    if (p == Profile::sh4) return;                                 // the SH-4 refuses these: what is counted from the program counter, counted from where the jump goes
    a.align(4);
    a.function("literal_in_bra");
    const auto l3 = a.label();
    a.bra(l3); a.op(Op::mov_l_pc, r0, 0, 1); a.nop(); a.nop();
    a.bind(l3); a.rts(); a.nop(); a.word(0x11111111);
    a.function("address_in_bra");
    const auto l4 = a.label();
    a.bra(l4); a.op(Op::mova, 0, 0, 3); a.nop(); a.nop();
    a.bind(l4); a.rts(); a.nop(); a.word(0);
    a.function("literal_in_bts");                                  // the jump is taken: from the destination; it is not: from the slot
    const auto l5 = a.label();
    a.tst(r4, r4); a.bt_s(l5); a.op(Op::mov_w_pc, r0, 0, 4); a.rts(); a.nop(); a.nop();
    a.bind(l5); a.rts(); a.nop();
    a.half(0x1234); a.half(0); a.half(0); a.half(0x8765);
    const auto reads = a.label();
    a.align(4);
    a.function("literal_in_rts");                                  // the callee reads a literal of the caller: only the return address says which
    a.push_pr(); a.bsr(reads); a.nop(); a.pop_pr(); a.rts(); a.nop(); a.word(0x33333333);
    a.bind(reads);
    a.function("reads_from_caller");
    a.rts(); a.op(Op::mov_l_pc, r0, 0, 1);
}

// Returns that go elsewhere: setjmp and longjmp of a C library, a return that skips a level, two tasks that hand over to each other. `word`: where the tasks write.
inline void returns_guest(Assembler& a, uint32_t word) {
    const auto save = a.bound();
    a.function("save");                                            // (block): 0; and once more what restore() is given
    for (unsigned r = 8; r < 16; ++r) a.store_disp(Reg(r), 4 * (r - 8), r4);
    a.op(Op::sts_pr, r0); a.store_disp(r0, 32, r4); a.rts(); a.mov(0, r0);
    const auto restore = a.bound();
    a.function("restore");                                         // (block, v)
    for (unsigned r = 8; r < 16; ++r) a.load_disp(4 * (r - 8), r4, Reg(r));
    a.load_disp(32, r4, r0); a.op(Op::lds_pr, 0, r0); a.rts(); a.mov(r5, r0);
    const auto deep = a.bound(), bottom = a.label();
    a.function("deep");                                            // (block, n): n levels further down, and out of all of them at once
    a.push_pr(); a.tst(r5, r5); a.bt(bottom); a.bsr(deep); a.add(-1, r5); a.pop_pr(); a.rts(); a.nop();
    a.bind(bottom); a.bsr(restore); a.mov(42, r5); a.pop_pr(); a.rts(); a.nop();
    a.function("escape");                                          // (block, n)
    const auto out = a.label();
    a.push_pr(); a.push(r8); a.push(r9); a.mov(r4, r8); a.mov(r5, r9);
    a.bsr(save); a.nop(); a.tst(r0, r0); a.bf_s(out); a.mov(r8, r4);
    a.bsr(deep); a.mov(r9, r5); a.mov(-1, r0);
    a.bind(out); a.pop(r9); a.pop(r8); a.pop_pr(); a.rts(); a.nop();

    a.function("through");                                         // (_, f): f() + 1
    a.push_pr(); a.jsr(r5); a.nop(); a.add(1, r0); a.pop_pr(); a.rts(); a.nop();
    a.function("skip");                                            // takes the return address of its caller from the stack
    a.mov(100, r0); a.pop_pr(); a.rts(); a.nop();

    const auto hand_over = a.bound();
    a.function("switch_task");                                     // (from, to): r15, PR and r8 in a block each
    a.store(32, r15, r4); a.op(Op::sts_pr, r0); a.store_disp(r0, 4, r4); a.store_disp(r8, 8, r4);
    a.load(32, r5, r15); a.load_disp(4, r5, r0); a.op(Op::lds_pr, 0, r0); a.load_disp(8, r5, r8); a.rts(); a.nop();

    // r8: the task's block. Three times: puts its number behind the digits of the word, and gives the processor to the other one. The loop begins 6 bytes behind the function; there the test lets the second task start.
    a.align(4);
    a.function("task");
    a.push_pr(); a.mov(3, r0); a.store_disp(r0, 12, r8);
    const auto loop = a.bound();
    a.literal(word, r1); a.load(32, r1, r2); a.mov(r2, r3); a.shll2(r2); a.add(r3, r2); a.shll(r2);
    a.mov(r8, r0); a.op(Op::shlr8, r0); a.op(Op::and_imm, 0, 0, 15); a.add(r0, r2); a.store(32, r2, r1);
    a.mov(r8, r4); a.mov(r8, r5); a.mov(3, r0); a.op(Op::shll8, r0); a.op(Op::xor_, r5, r0);
    a.bsr(hand_over); a.nop();
    a.load_disp(12, r8, r0); a.dt(r0); a.bf_s(loop); a.store_disp(r0, 12, r8);
    a.pop_pr(); a.rts(); a.nop();
    a.pool();
}

// Interrupts, traps, SR, sleep.
inline void interrupts_guest(Assembler& a, Profile p, uint32_t ram) {
    const auto leaf = a.label();
    a.function("handler");                                         // ++counter; where = the address it goes back to. The slot of `rte` sees the status register of the program again, and its registers
    a.push(r1); a.push(r2);
    if (p == Profile::sh4) a.op(Op::stc_spc, r1); else a.load_disp(8, r15, r1);
    a.literal(ram + kWhere, r2); a.store(32, r1, r2);
    a.literal(ram + kCounter, r2); a.load(32, r2, r1); a.add(1, r1); a.store(32, r1, r2);
    a.pop(r2); a.pop(r1); a.rte(); a.op(Op::stc_sr, r3);
    a.pool();
    a.function("late");                                            // a handler that does nothing, and changes in the slot what `rte` has read: SPC, or the stack pointer
    a.rte();
    if (p == Profile::sh4) a.op(Op::ldc_spc, 0, r2); else a.add(-8, r15);

    const auto passes = a.label();
    a.function("patient");                                         // a handler that lets more urgent ones in while it works; seen = the counter then
    a.push(r1); a.push(r2); a.push_pr();
    if (p == Profile::sh4) {
        a.op(Op::stc_l_ssr, r15); a.op(Op::stc_l_spc, r15);
        a.op(Op::stc_sr, r1); a.literal(~kSrBl, r2); a.op(Op::and_, r1, r2); a.op(Op::ldc_sr, 0, r1);
    }
    a.bsr(passes); a.nop();
    a.literal(ram + kCounter, r1); a.load(32, r1, r2); a.literal(ram + kSeen, r1); a.store(32, r2, r1);
    if (p == Profile::sh4) { a.op(Op::ldc_l_spc, 0, r15); a.op(Op::ldc_l_ssr, 0, r15); }
    a.pop_pr(); a.pop(r2); a.pop(r1); a.rte(); a.nop();
    a.pool();

    const auto elsewhere = a.label();
    a.function("deserter");                                        // a handler that goes back to another place, as a scheduler does
    a.literal(elsewhere, r1);
    if (p == Profile::sh4) a.op(Op::ldc_spc, 0, r1); else a.store(32, r1, r15);
    a.rte(); a.nop();
    a.pool();
    a.bind(elsewhere);
    a.function("elsewhere");
    a.rts(); a.mov(77, r0);

    a.bind(leaf);
    a.function("quiet");
    a.rts(); a.nop();
    a.bind(passes);
    a.function("passes");                                          // a function that calls looks at the time when it begins
    a.push_pr(); a.bsr(leaf); a.nop(); a.pop_pr(); a.rts(); a.nop();

    const auto open = a.label();
    a.function("critical");                                        // a section that ends with `rts ; ldc r0,sr`: what waited has come when the counter is read
    a.push_pr(); a.bsr(open); a.nop(); a.bsr(passes); a.nop();
    a.literal(ram + kCounter, r1); a.load(32, r1, r0); a.pop_pr(); a.rts(); a.nop();
    a.pool();
    a.bind(open);
    a.function("open_and_leave");
    a.mov(0, r0); a.rts(); a.op(Op::ldc_sr, 0, r0);
    a.function("open_here");                                       // the same without a slot: it comes before the next instruction
    a.mov(0, r0); a.op(Op::ldc_sr, 0, r0); a.literal(ram + kCounter, r1); a.load(32, r1, r0); a.rts(); a.nop();
    a.function("open_from_stack");
    a.mov(0, r0); a.push(r0); a.op(Op::ldc_l_sr, 0, r15); a.literal(ram + kCounter, r1); a.load(32, r1, r0); a.rts(); a.nop();
    a.pool();

    a.function("nap");
    a.mov(1, r0); a.op(Op::sleep); a.add(1, r0); a.rts(); a.nop();
    a.function("nap_in_slot");
    const auto woken = a.label();
    a.mov(1, r0); a.bra(woken); a.op(Op::sleep); a.rts(); a.mov(9, r0);
    a.bind(woken); a.rts(); a.add(2, r0);
    a.function("nap_and_return");
    a.mov(4, r0); a.rts(); a.op(Op::sleep);
    a.function("trap");
    a.mov(5, r0); a.op(Op::trapa, 0, 0, 33); a.add(1, r0); a.rts(); a.nop();

    a.function("wait");                                            // (p): until *p is not 0
    const auto look = a.bound();
    a.load(32, r4, r0); a.tst(r0, r0); a.bt(look); a.rts(); a.nop();
    a.function("wait_by_hand");                                    // (p, f): the same, but the loop is closed by a jump to f, which the test gives: 2 bytes behind the function. The other jump to it is never taken
    const auto head = a.label(), done = a.label();
    a.nop();
    a.bind(head);
    a.load(32, r4, r0); a.tst(r0, r0); a.bf(done); a.cmp_eq(r0, r0); a.bf(head); a.jmp(r5); a.nop();
    a.bind(done); a.rts(); a.nop();
    a.function("wait_for_flag");
    a.literal(ram + kFlag, r1);
    const auto look_again = a.bound();
    a.load(32, r1, r0); a.tst(r0, r0); a.bt(look_again); a.rts(); a.nop();
    a.pool();
}

// The other view of the memory, the memories inside the processor, hooks and functions that the port replaces.
inline void places_guest(Assembler& a, Profile p, uint32_t ram, uint32_t twice, uint32_t hooked[2]) {
    a.function("far_twice");                                       // calls twice() past the cache
    a.push_pr(); a.literal(twice + kUncached, r1); a.jsr(r1); a.nop(); a.pop_pr(); a.rts(); a.mov(r4, r0);
    a.function("past_the_cache");                                  // jumps to itself past the cache, as a routine does before it switches the cache off
    a.literal(a.here() + 10 + kUncached, r1); a.jmp(r1); a.nop(); a.rts(); a.mov(1, r0); a.rts(); a.mov(5, r0);
    const auto far_return = a.label();
    a.function("far_return");                                      // the callee returns past the cache
    a.push_pr(); a.bsr(far_return); a.nop(); a.add(1, r0); a.pop_pr(); a.rts(); a.nop();
    a.bind(far_return);
    a.function("returns_far");
    a.op(Op::sts_pr, r1); a.literal(kUncached, r2); a.add(r2, r1); a.op(Op::lds_pr, 0, r1); a.rts(); a.mov(20, r0);
    a.pool();

    if (p == Profile::sh4) {
        a.function("queue");                                       // (v): two words in a store queue, sent; then the counter
        a.literal(0xE0000000u, r1); a.store(32, r4, r1); a.store_disp(r4, 4, r1); a.op(Op::pref, r1);
        a.literal(ram + kCounter, r2); a.load(32, r2, r0); a.rts(); a.nop();
        a.function("queue_in_slot");
        a.literal(0xE0000020u, r1); a.rts(); a.op(Op::pref, r1);
        a.function("caches");
        a.op(Op::ocbi, r4); a.op(Op::ocbp, r5); a.rts(); a.op(Op::ocbwb, r4);
    } else {
        a.function("cache_memory");                                // (v): the cache as memory
        a.literal(0xC0000010u, r1); a.store(32, r4, r1); a.op(Op::tas_b, r1); a.load(16, r1, r0); a.rts(); a.nop();
    }
    a.pool();

    a.function("hooked");
    a.mov(1, r0);
    hooked[0] = a.here();
    a.nop(); a.rts();
    hooked[1] = a.here();
    a.add(1, r0);
    const auto replaced = a.bound();
    a.function("replaced");
    a.rts(); a.mov(r4, r0);
    a.function("calls_replaced");
    a.push_pr(); a.bsr(replaced); a.nop(); a.pop_pr(); a.rts(); a.nop();
}

// Arithmetic as compilers write it.
inline void arithmetic_guest(Assembler& a) {
    a.function("divide");                                          // unsigned(r4) / unsigned(r5), one step of the division for each bit
    a.mov(0, r0); a.op(Op::div0u);
    for (int i = 0; i < 32; ++i) { a.op(Op::rotcl, r4); a.op(Op::div1, r0, r5); }
    a.op(Op::rotcl, r4); a.rts(); a.mov(r4, r0);
    a.function("inner_product");                                   // (const int* a, const int* b, int n): the low 32 bits; MACH has the high ones
    a.op(Op::clrmac);
    const auto loop = a.bound();
    a.op(Op::mac_l, r4, r5); a.dt(r6); a.bf(loop); a.rts(); a.op(Op::sts_macl, r0);
    a.function("squares");                                         // (const short* a, int n): products of numbers that follow each other, a[0] * a[1] + a[2] * a[3] ...
    a.op(Op::clrmac);
    const auto next = a.bound();
    a.op(Op::mac_w, r4, r4); a.dt(r5); a.bf(next); a.rts(); a.op(Op::sts_macl, r0);
}

}  // namespace nue::legacy::sh::test
