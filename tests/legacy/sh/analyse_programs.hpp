// Small programs that several tests of the analysis look at. Offsets beside the code are from the first byte.
#pragma once

#include "analyse_support.hpp"

namespace nue::legacy::sh::test {

// The first guest of the family: 108 bytes that hold a loop, a call through a literal, a switch as Hitachi's compiler makes it, a branch into a delay slot and a return whose slot loads PR. Nobody names `twice`.
inline Program first_guest(Profile p) {
    const uint32_t b = base_of(p);
    Assembler a(b, p);
    a.function("sum");                                           // 00
    a.mov(0, r0);
    const auto loop = a.bound();                                 // 02
    a.load_inc(32, r4, r1); a.dt(r5); a.bf_s(loop); a.add(r1, r0);
    a.rts(); a.nop();
    const auto twice = a.bound();                                // 0E
    a.rts(); a.add(r4, r4);
    a.function("calls");                                         // 12
    a.push_pr(); a.literal(twice, r1);
    a.jsr(r1); a.mov(0, r1);                                     // 16
    a.mov(r4, r0); a.add(r1, r0); a.pop_pr();                    // 1A
    a.rts(); a.nop();
    a.pool();                                                    // 24
    a.function("pick");                                          // 28
    const auto table = a.label(), other = a.label(), c0 = a.label(), c1 = a.label(), c2 = a.label();
    a.mov(3, r1); a.cmp_hs(r1, r4); a.bt(other);
    a.mov(r4, r0); a.shll(r0); a.mov(r0, r1); a.mova(table); a.load_r0(16, r1, r0);
    a.braf(r0); a.nop();                                         // 38
    a.bind(table);                                               // 3C
    a.distance(c0, b + 0x3C); a.distance(c1, b + 0x3C); a.distance(c2, b + 0x3C);
    a.bind(c0); a.rts(); a.mov(10, r0);                          // 42
    a.bind(c1); a.rts(); a.mov(20, r0);                          // 46
    a.bind(c2); a.rts(); a.mov(30, r0);                          // 4A
    a.bind(other); a.rts(); a.mov(-1, r0);                       // 4E
    a.function("intoslot");                                      // 52
    const auto t1 = a.label(), t2 = a.label();
    a.cmp_eq(0); a.bf(t1);
    a.bra(t2);                                                   // 56
    a.bind(t1); a.add(1, r4);                                    // 58: the slot, and a target
    a.add(16, r4);
    a.bind(t2); a.rts(); a.mov(r4, r0);                          // 5C
    a.function("latch");                                         // 60
    a.literal(0x12345678, r0); a.push(r0); a.rts(); a.pop_pr();
    a.pool();                                                    // 68
    return a.program("guest");
}

// Two functions that end in the same code, which calls a worker whose address both keep in r8. `behind`: a third function lies between them and that code, and does not have it.
inline Program shared_tail(Profile p, bool behind) {
    Assembler a(base_of(p), p);
    const auto tail = a.label(), worker = a.label();
    a.function("one");                                           // 00
    a.push_pr(); a.literal(worker, r8); a.bra(tail); a.mov(1, r4);
    const auto middle = [&] { a.function("middle"); a.rts(); a.mov(7, r0); };
    if (!behind) middle();                                       // 08
    a.function("two");                                           // 0C, or 08
    a.push_pr(); a.literal(worker, r8);
    if (behind) { a.bra(tail); a.mov(2, r4); middle(); }         // 10
    else a.mov(2, r4);
    a.bind(tail);                                                // 12, or 14
    a.jsr(r8); a.nop();
    a.pop_pr(); a.rts(); a.nop();
    a.pool();                                                    // 1C, or 20
    a.bind(worker);                                              // 24, or 28
    a.rts(); a.add(r4, r4);
    return a.program("tails");
}

// A function that stores to the literal of another one.
inline Program patched_literal(Profile p) {
    Assembler a(base_of(p), p);
    a.function("patch");                                         // 00
    a.literal(base_of(p) + 0x14, r1); a.store(32, r4, r1); a.rts(); a.nop();
    a.pool();                                                    // 08
    a.function("user");                                          // 0C
    a.literal(5, r0); a.rts(); a.nop();
    a.pool();                                                    // 14, behind two bytes of padding
    return a.program("patched");
}

// A call that does not come back, with a text behind it that decodes as instructions, a jump that nobody can follow, and a call through a table with an index that nobody checks.
inline Program loose_ends(Profile p) {
    Assembler a(base_of(p), p);
    a.function("main");                                          // 00
    a.tst(r4, r4);
    const auto quit = a.label(), go = a.label(), table = a.label(), f = a.label(), g = a.label();
    a.bt(quit);
    a.literal(table, r1); a.load_r0(32, r1, r1); a.jsr(r1); a.nop();
    a.bind(go);                                                  // 0C
    a.jmp(r5); a.nop();
    a.bind(quit);                                                // 10
    a.literal(0xA0000000u, r1); a.jsr(r1); a.nop();
    for (char c : {'<', '3', '<', '3', '<', '3', '<', '\0'}) a.byte(uint8_t(c));         // 16
    a.half(0xFFFF);
    a.pool();                                                    // 20
    a.bind(table);                                               // 28
    a.address(f); a.address(g);
    a.half(0xFFFF); a.half(0xFFFF);
    a.bind(f); a.rts(); a.mov(1, r0);                            // 34
    a.bind(g); a.rts(); a.mov(2, r0);                            // 38
    return a.program("ends");
}

}  // namespace nue::legacy::sh::test
