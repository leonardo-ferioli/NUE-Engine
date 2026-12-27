// Every way that a function calls, returns, loops and jumps, as compilers and people write it for the ARMv4T, and the same with what the ARMv5TE added.
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static Program program(const char* name, Isa isa) {
    A32Asm a(0x08000000);
    Program p;
    p.name = name;
    p.isa = isa;
    const auto arm = [&](const char* label) { a.pool(); a.align(4); a.label(label); p.functions.push_back({a.here(), 0, label, false}); };
    const auto thumb = [&](const char* label) { a.pool(); a.align(4); a.label(label); p.functions.push_back({a.here() | 1, 0, label, false}); };

    // ---- switches: guest.cmake knows these addresses
    thumb("thumb_switch");                          // r0: 10, 20, 30, 40 for 0 to 3, 99 for the rest
    a.t_cmp(0, 3);
    a.t_b("thumb_default", HI);
    a.t_lsl(0, 0, 2);
    a.t_adr(1, "thumb_table");
    a.t_mem(Mem::LDR, 0, 1, reg(0));
    a.t_mov_any(15, 0);
    a.label("thumb_table");                         // 0x0C
    for (const char* c : {"thumb_0", "thumb_1", "thumb_2", "thumb_3"}) a.word_of(c, 1);
    a.label("thumb_0"); a.t_mov(0, 10); a.t_bx(14); // 0x1C
    a.label("thumb_1"); a.t_mov(0, 20); a.t_bx(14);
    a.label("thumb_2"); a.t_mov(0, 30); a.t_bx(14);
    a.label("thumb_3"); a.t_mov(0, 40); a.t_bx(14);
    a.label("thumb_default"); a.t_mov(0, 99); a.t_bx(14);
    arm("arm_switch");                              // 0x30. r0: 1, 2, 1 (by way of case 0), 4, and -1 for the rest
    a.cmp(0, imm(3));
    a.dp(ADD, 15, 15, reg(0, LSL, 2), false, LS);
    a.b("arm_default");
    for (const char* c : {"arm_0", "arm_1", "arm_2", "arm_3"}) a.b(c);
    a.label("arm_0"); a.mov(0, imm(1)); a.bx(14);
    a.label("arm_1"); a.mov(0, imm(2)); a.bx(14);
    a.label("arm_2"); a.mov(0, imm(0)); a.b("arm_switch");
    a.label("arm_3"); a.mov(0, imm(4)); a.bx(14);
    a.label("arm_default"); a.dp(MVN, 0, 0, imm(0)); a.bx(14);

    // ---- loops and calls
    arm("sum");                                     // r0 + ... + 1
    a.mov(1, imm(0));
    a.label("sum_again");
    a.add(1, 1, reg(0));
    a.subs(0, 0, imm(1));
    a.b("sum_again", NE);
    a.mov(0, reg(1));
    a.bx(14);
    arm("product");
    a.mul(2, 0, 1);
    a.mov(0, reg(2));
    a.bx(14);
    arm("nested");                                  // for i = r0..1, for j = 3..1: the sum of i * j
    a.push(0x4070);
    a.mov(4, reg(0));
    a.mov(6, imm(0));
    a.label("nested_outer");
    a.mov(5, imm(3));
    a.label("nested_inner");
    a.mov(0, reg(4));
    a.mov(1, reg(5));
    a.bl("product");
    a.add(6, 6, reg(0));
    a.subs(5, 5, imm(1));
    a.b("nested_inner", NE);
    a.subs(4, 4, imm(1));
    a.b("nested_outer", NE);
    a.mov(0, reg(6));
    a.pop(0x4070);
    a.bx(14);
    thumb("t_sum");                                 // the same as sum, with a call in the loop
    a.t_push(0x30, true);
    a.t_lsl(4, 0, 0);
    a.t_mov(5, 0);
    a.label("t_sum_again");
    a.t_lsl(0, 4, 0);
    a.t_bl("t_same");
    a.t_add3(5, 5, 0);
    a.t_sub(4, 1);
    a.t_cmp(4, 0);
    a.t_b("t_sum_again", GT);
    a.t_lsl(0, 5, 0);
    a.t_pop(0x30, false);
    a.t_pop(0x08, false);
    a.t_bx(3);
    thumb("t_same");
    a.t_bx(14);
    arm("twice");                                   // leaves the flags as they were
    a.mov(0, reg(0, LSL, 1));
    a.bx(14);
    arm("sometimes_calls");                         // 2 x from 10 on, x + 100 below. The flags are read again after the call
    a.push(0x4000);
    a.cmp(0, imm(10));
    a.bl("twice", GE);
    a.dp(ADD, 0, 0, imm(100), false, LT);
    a.pop(0x4000);
    a.bx(14);
    arm("returns_early");                           // 7 for 0; x below 5; x - 5
    a.cmp(0, imm(0));
    a.mov(0, imm(7), EQ);
    a.bx(14, EQ);
    a.cmp(0, imm(5));
    a.bx(14, LT);
    a.sub(0, 0, imm(5));
    a.bx(14);
    arm("pops_pc");                                 // called from ARM code only: the ARMv4T cannot change state here
    a.push(0x4010);
    a.mov(4, reg(0));
    a.bl("twice");
    a.add(0, 0, reg(4));
    a.pop(0x8010);
    arm("fib");
    a.push(0x4030);
    a.cmp(0, imm(2));
    a.b("fib_leaf", LT);
    a.mov(4, reg(0));
    a.sub(0, 4, imm(1));
    a.bl("fib");
    a.mov(5, reg(0));
    a.sub(0, 4, imm(2));
    a.bl("fib");
    a.add(0, 0, reg(5));
    a.pop(0x8030);
    a.label("fib_leaf");
    a.bl("visits_the_host");
    a.pop(0x8030);
    arm("visits_the_host");                         // r0 goes round through a host function, which may drop every frame above a32_run
    a.push(0x4010);
    a.mov(4, reg(0));
    a.ldr_value(12, 0x0F000000);
    a.mov(14, reg(15));
    a.bx(12);
    a.mov(0, reg(4));
    a.pop(0x8010);
    arm("asks_the_console");                        // r0 = 3 system calls, each adds the number
    a.push(0x4010);
    a.mov(4, imm(3));
    a.label("asks_again");
    a.svc(5);
    a.subs(4, 4, imm(1));
    a.b("asks_again", NE);
    a.pop(0x8010);

    // ---- calls through registers
    thumb("t_triple");
    a.t_lsl(1, 0, 1);
    a.t_add3(0, 0, 1);
    a.t_bx(14);
    arm("by_hand");                                 // r1(r0) + 1
    a.push(0x4000);
    a.mov(14, reg(15));
    a.bx(1);
    a.add(0, 0, imm(1));
    a.pop(0x4000);
    a.bx(14);
    arm("by_memory");                               // *r1 (r0) + 2: a load into pc
    a.push(0x4000);
    a.mov(14, reg(15));
    a.ldr(15, 1);
    a.add(0, 0, imm(2));
    a.pop(0x4000);
    a.bx(14);
    thumb("t_via");                                 // r1(r0) + 3, as compilers do it without blx
    a.t_push(0x10, true);
    a.t_lsl(4, 1, 0);
    a.t_bl("via_r4");
    a.t_add(0, 3);
    a.t_pop(0x10, false);
    a.t_pop(0x08, false);
    a.t_bx(3);
    thumb("via_r4");
    a.t_bx(4);
    a.half(0x46C0);
    arm("to_thumb");                                // the veneer from ARM to Thumb
    a.word(0xE59FC000);                             // ldr r12, [pc]
    a.bx(12);
    a.word_of("t_triple", 1);
    thumb("to_arm");                                // and back: bx pc, then ARM code
    a.t_bx(15);
    a.half(0x46C0);
    a.label("to_arm_there");
    p.functions.push_back({a.here(), 0, "to_arm_there", false});
    a.b("twice");
    arm("both_veneers");                            // 3 x by one, 2 of that by the other
    a.push(0x4000);
    a.bl("to_thumb");
    a.adr(12, "through_arm", 1);
    a.mov(14, reg(15));
    a.bx(12);
    a.pop(0x4000);
    a.bx(14);
    thumb("through_arm");
    a.t_push(0, true);
    a.t_bl("to_arm");
    a.t_pop(0x08, false);
    a.t_bx(3);

    // ---- jumps between functions
    arm("even");                                    // 1 or 0, by two functions that jump into each other
    a.cmp(0, imm(0));
    a.mov(0, imm(1), EQ);
    a.bx(14, EQ);
    a.sub(0, 0, imm(1));
    a.b("odd");
    arm("odd");
    a.cmp(0, imm(0));
    a.b("odd_not", EQ);
    a.sub(0, 0, imm(1));
    a.b("even");
    a.label("odd_not");
    a.mov(0, imm(0));
    a.bx(14);
    arm("falls_into");                              // (x + 1) * 2
    a.add(0, 0, imm(1));
    arm("doubles");
    a.add(0, 0, reg(0));
    a.bx(14);
    a.label("low_part");                            // code of the next function that lies before its start
    a.add(0, 0, imm(3));
    a.bx(14);
    arm("starts_late");                             // x + 3, or 50 from 10 on; and a pool in the middle
    a.cmp(0, imm(10));
    a.b("low_part", LT);
    a.b("over_the_pool");
    a.word(0xFFFFFFFF);
    a.label("over_the_pool");
    a.mov(0, imm(50));
    a.bx(14);

    // ---- flags as a result
    arm("compares_64");                             // r1:r0 with r3:r2
    a.cmp(1, reg(3));
    a.dp(CMP, 0, 0, reg(2), true, EQ);
    a.bx(14);
    arm("less_64");
    a.push(0x4000);
    a.bl("compares_64");
    a.mov(0, imm(0));
    a.mov(0, imm(1), CC);
    a.pop(0x4000);
    a.bx(14);

    // ---- exceptions: from IRQ mode back to the mode before, into both states
    arm("leaves_irq");                              // x + 1, with the flags that r1 has in its upper bits
    a.msr_control(0x92);
    a.and_(1, 1, imm(0xF0000000));
    a.orr(1, 1, imm(0x1F));
    a.msr(9, 1, true);
    a.adr(14, "after_irq");
    a.dp(MOV, 15, 0, reg(14), true);
    arm("after_irq");
    a.dp(ADD, 0, 0, imm(1), false, VS);
    a.bx(14);
    arm("leaves_irq_to_thumb");                     // x + 2
    a.msr_control(0x92);
    a.mov(1, imm(0x3F));
    a.msr(9, 1, true);
    a.adr(14, "after_irq_thumb");
    a.add(14, 14, imm(4));
    a.dp(SUB, 15, 14, imm(4), true);
    thumb("after_irq_thumb");
    a.t_add(0, 2);
    a.t_bx(14);

    if (isa == Isa::V5TE) {
        arm("blx_there");                           // 3 (3 x) + 1
        a.push(0x4000);
        a.blx("t_triple");
        a.ldr_lit(3, "address_of_triple");
        a.blx_reg(3);
        a.add(0, 0, imm(1));
        a.pop(0x8000);
        a.label("address_of_triple");
        a.word_of("t_triple", 1);
        thumb("blx_back");                          // 2 (2 x), popped into either state
        a.t_push(0, true);
        a.t_blx("twice");
        a.t_ldr_lit(3, "address_of_twice");
        a.t_blx_reg(3);
        a.t_pop(0, true);
        a.align(4);
        a.label("address_of_twice");
        a.word_of("twice");
        arm("jumps_through_memory");                // a load into pc takes the state from the address: 3 x
        a.ldr(15, 1);
    }

    Segment s;
    s.name = "rom";
    s.address = 0x08000000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::string error;
    const std::filesystem::path folder = argv[1];
    if (save(program("flow4", Isa::V4T), folder / "flow4", &error) && save(program("flow5", Isa::V5TE), folder / "flow5", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
