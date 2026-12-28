// Interpreted code among translated code, written by hand on both sides: calls in both directions, frames that are thrown away across them, places in the middle of a translated function,
// recursion deeper than there is room for, and a C++ exception of the host. What the recompiler's own guests do in all mixtures is in mixed/run.cpp.
#include "guest.hpp"

using namespace interp_test;

static A32InterpResult g_result;                                // of the last interpreter that ended
static void counted(Guest& g) {
    g.host.miss = [](A32Context& c, uint8_t* base, uint32_t key) { g_result = a32_interpret(c, base, key, Isa::V4T); };
}

// Translated functions lie where there is no code: only the table knows them.
constexpr uint32_t kTranslated = kRam + 0x40000, kSecond = kRam + 0x41000, kInner = kCode + 0x800;
static uint32_t g_trace;
static size_t g_waiting;

TEST_CASE(a_loop) {
    Guest g(Isa::V4T);
    counted(g);
    g.put([](A32Asm& a) {                                       // r0 + ... + 1
        a.mov(1, imm(0));
        a.label("again");
        a.add(1, 1, reg(0));
        a.subs(0, 0, imm(1));
        a.b("again", NE);
        a.mov(0, reg(1));
        a.bx(14);
    });
    g.c.budget = 1000;
    CHECK_EQ(g.call(kCode, {10}), 55u);
    CHECK_EQ(g_result.instructions, 33u);                       // 1 + 3 * 10 + 2
    CHECK_EQ(g.c.budget, 1000 - 33);                            // one unit each
}

// ---- outer (interpreted) calls the translated function with r4, that calls inner (interpreted), and back
A32_FUNC(calls_back) {
    g_trace = g_trace << 4 | 2;
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    A32_CALL_KEY(kInner, kTranslated + 0x10);
    g_trace = g_trace << 4 | 4;
    c.r[0] = c.r[0] * 10;
    c.r[14] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[14]);
}
static void calls_and_returns(Isa isa) {
    Guest g(isa);
    g.host.svc = [](A32Context& c, uint8_t*, uint32_t number) { g_trace = g_trace << 4 | number; g_waiting = c.depth; };
    g.code.set(kTranslated, &calls_back);
    g.put([](A32Asm& a) {                                       // outer(x, leaves): 10 (x + 1) + 1000, or what inner says when it returns for the function between them
        a.push(0x4030);
        a.svc(1);
        a.mov(4, reg(1));
        bl_to(a, kTranslated);
        a.add(0, 0, imm(1000));
        a.svc(5);
        a.pop(0x4030);
        a.bx(14);
    });
    g.put([](A32Asm& a) {                                       // inner(x), with the word on the stack that its caller put there
        a.svc(3);
        a.add(0, 0, imm(1));
        a.cmp(4, imm(0));
        a.bx(14, EQ);
        a.ldr(14, 13);                                          // back to outer, and the frame between is over
        a.add(13, 13, imm(8));
        a.mov(0, imm(7));
        a.bx(14);
    }, kInner);
    g_trace = 0;
    CHECK_EQ(g.call(kCode, {4, 0}), 1050u);
    CHECK_EQ(g_trace, 0x12345u);
    CHECK_EQ(g_waiting, 1u);                                    // at the last system call only the host waits
    for (int n = 0; n < 3; ++n) {
        g_trace = 0;
        CHECK_EQ(g.call(kCode, {4, 1}), 1007u);
        CHECK_EQ(g_trace, 0x1235u);                             // the translated function never went on
    }
}
TEST_CASE(calls_across) { for (const Isa isa : {Isa::V4T, Isa::V5TE}) calls_and_returns(isa); }

// ---- a jump into a translated function, and through a register: it runs in the place of the interpreted one and returns to its caller
A32_FUNC(doubles) {
    ++g_trace;
    c.r[0] += c.r[0];
    A32_RETURN(c.r[14]);
}
TEST_CASE(tail_calls) {
    Guest g(Isa::V4T);
    g.code.set(kTranslated, &doubles);
    const A32Asm a = g.put([](A32Asm& b) {
        b.label("directly");
        b.add(0, 0, imm(1));
        b_to(b, kTranslated);
        b.label("by_register");
        b.ldr_value(3, kTranslated);
        b.add(0, 0, imm(2));
        b.bx(3);
        b.label("both");
        b.push(0x4000);
        b.bl("directly");
        b.bl("by_register");
        b.pop(0x4000);
        b.bx(14);
        b.label("thumb");                                       // through the helper that Thumb code of the ARMv4T calls registers with
        b.t_push(0, true);
        b.t_ldr_value(3, kTranslated);
        b.t_bl("via_r3");
        b.t_add(0, 1);
        b.t_pop(8, false);
        b.t_bx(3);
        b.label("via_r3");
        b.t_bx(3);
        b.half(0x46C0);
    });
    g_trace = 0;
    CHECK_EQ(g.call(a.address("directly"), {4}), 10u);
    CHECK_EQ(g.call(a.address("by_register"), {4}), 12u);
    CHECK_EQ(g.call(a.address("both"), {4}), 24u);
    CHECK_EQ(g.call(a.address("thumb") | 1, {4}), 9u);
    CHECK_EQ(g_trace, 5u);
}

// ---- the guest is in the middle of a function that has a translation, at a place that is no row of the table. The interpreter goes on there, and gives the guest back at the first
// place that it comes to by a jump or a return and that is one
A32_FUNC(counts_down) {
    ++g_trace;
    if (c.r[15] == kCode + 8) goto L_again;
    c.r[1] = 0;
L_again: ;
    do { c.r[1] += c.r[0]; } while (--c.r[0]);
    c.r[0] = c.r[1];
    A32_RETURN(c.r[14]);
}
TEST_CASE(back_to_the_translation) {
    Guest g(Isa::V4T);
    counted(g);
    g.put([](A32Asm& a) {
        a.mov(1, imm(0));
        a.nop();
        a.label("again");                                       // kCode + 8, a row
        a.add(1, 1, reg(0));
        a.subs(0, 0, imm(1));                                   // kCode + 12, none
        a.b("again", NE);
        a.mov(0, reg(1));
        a.bx(14);
    });
    g.code.set(kCode, &counts_down);
    g.code.set(kCode + 8, &counts_down);
    g.c.r[1] = 100;
    g_trace = 0;
    CHECK_EQ(g.call(kCode + 12, {5}), 100u + 10u);              // 5 is not added
    CHECK_EQ(g_result.instructions, 2u);
    CHECK_EQ(g_trace, 1u);
    CHECK_EQ(g.call(kCode + 12, {1, 50}), 50u);                 // it ends without coming by
    CHECK_EQ(g_result.instructions, 4u);
    CHECK_EQ(g_trace, 1u);
}

// ---- recursion: sum(n) = n + sum(n - 1), 50,000 calls deep on the host's stack of a few frames; and with room for 200, where the calls are dropped again and again
TEST_CASE(recursion) {
    for (const uint32_t room : {1u << 16, 200u}) {
        Guest g(Isa::V5TE, room);
        g.host.svc = [](A32Context&, uint8_t*, uint32_t) { g_stack.look(); };
        g.put([](A32Asm& a) {
            a.label("sum");
            a.svc(0);
            a.cmp(0, imm(0));
            a.bx(14, EQ);
            a.push(0x4001);
            a.sub(0, 0, imm(1));
            a.bl("sum");
            a.pop(0x4002);
            a.add(0, 0, reg(1));
            a.bx(14);
        });
        CHECK_EQ(g.call(kCode, {50000}), 50000u * 50001u / 2);
        std::printf("  room for %u calls: %zu bytes of the host's stack for 50,000\n", room, g_stack.used());
        CHECK(g_stack.used() < 2048);
    }
}

// ---- longjmp by hand: 100,000 times out of two calls, back to a place in the same function. The list of waiting calls does not grow
TEST_CASE(longjmp) {
    Guest g(Isa::V4T);
    static uint32_t most;
    most = 0;
    g.host.svc = [](A32Context& c, uint8_t*, uint32_t) { most = std::max(most, c.depth); };
    g.put([](A32Asm& a) {
        a.push(0x4030);
        a.mov(4, reg(0));
        a.mov(5, reg(13));
        a.label("again");
        a.subs(4, 4, imm(1));
        a.tst(4, imm(1));
        a.bl("one", NE);                                        // two calls take turns, so that no place is the last one
        a.bl("one", EQ);
        a.word(0xE7FFFFFF);
        a.label("caught");
        a.cmp(4, imm(0));
        a.b("again", NE);
        a.mov(0, imm(77));
        a.pop(0x4030);
        a.bx(14);
        a.label("one");
        a.push(0x4000);
        a.bl("two");
        a.label("two");
        a.push(0x4000);
        a.svc(0);
        a.mov(13, reg(5));
        a.adr(0, "caught");
        a.bx(0);
    });
    CHECK_EQ(g.call(kCode, {100000}), 77u);
    CHECK_EQ(Guest::last.times, 0);
    std::printf("  at most %u calls wait\n", most);
    CHECK(most <= 5);                                           // the host, both places of the function that catches, one, two
}

// ---- a system call of the host throws while calls of both kinds wait
TEST_CASE(host_exceptions) {
    Guest g(Isa::V4T);
    g.code.set(kTranslated, &calls_back);
    g.put([](A32Asm& a) {
        a.push(0x4000);
        bl_to(a, kTranslated);
        a.pop(0x4000);
        a.bx(14);
    });
    g.put([](A32Asm& a) { a.svc(9); a.bx(14); }, kInner);
    g.host.svc = [](A32Context&, uint8_t*, uint32_t) { throw std::runtime_error("enough"); };
    bool caught = false;
    g.c.r[13] = kStackTop;
    try { a32_run(g.c, nullptr, kCode, kA32HostKey); } catch (const std::runtime_error&) { caught = true; }
    CHECK(caught && g.c.depth == 0 && g.c.run == 0);
    g.host.svc = [](A32Context& c, uint8_t*, uint32_t number) { c.r[0] = number; };
    CHECK_EQ(g.call(kCode), 90u);
}

TEST_CASE(other_processors) {
    Guest g(Isa::V4T);
    const std::string said = stopped([&] { a32_interpret(g.c, nullptr, kCode, Isa::A64); });
    CHECK(has(said, "the interpreter is to run a64 code at 00101000"));
}

TEST_MAIN_BEGIN
RUN(a_loop);
RUN(calls_across);
RUN(tail_calls);
RUN(back_to_the_translation);
RUN(recursion);
RUN(longjmp);
RUN(host_exceptions);
RUN(other_processors);
TEST_MAIN_END
