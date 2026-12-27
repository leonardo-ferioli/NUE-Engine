// The run time without the recompiler: functions written by hand as the tool writes them. Modes, exceptions, and the guest going elsewhere than back to its caller: out of
// calls, out of callbacks that the host made, away for good from any depth, and round and round without the host's stack growing.
#include "a32/landing/hand.hpp"

#include <chrono>

using namespace hand;

static uint32_t g_trace;

// main calls middle, middle calls leaf. `leaf` leaves in the way that r0 asks for.
A32_FUNC(leaf) {
    g_trace = g_trace << 4 | 3;
    if (c.r[0] == 1) { c.r[13] += 8; A32_RETURN(c.r[5]); }                 // pops middle's frame: back to main
    if (c.r[0] == 2) A32_JUMP(0x4000);                                      // a tail call through a register
    A32_RETURN(c.r[14]);
}
A32_FUNC(tail) {
    g_trace = g_trace << 4 | 4;
    A32_RETURN(c.r[14]);
}
A32_FUNC(middle) {
    g_trace = g_trace << 4 | 2;
    c.r[5] = c.r[14];
    c.r[13] -= 8;
    A32_CALL(leaf, 0x3000, 0x2010);
    g_trace = g_trace << 4 | 5;
    c.r[13] += 8;
    A32_RETURN(c.r[5]);
}
A32_FUNC(top) {
    g_trace = 1;
    c.r[6] = c.r[14];
    A32_CALL_KEY(0x2000, 0x1010);
    g_trace = g_trace << 4 | 6;
    A32_RETURN(c.r[6]);
}

static void set_first(Machine& m) {
    m.code.set(0x1000, &top);
    m.code.set(0x2000, &middle);
    m.code.set(0x3000, &leaf);
    m.code.set(0x4000, &tail);
}

TEST_CASE(ways_back) {
    Machine m;
    set_first(m);
    a32_call(m.c, nullptr, 0x1000, {0});
    CHECK_EQ(g_trace, 0x12356u);
    a32_call(m.c, nullptr, 0x1000, {1});
    CHECK_EQ(g_trace, 0x1236u);                                             // middle never went on
    a32_call(m.c, nullptr, 0x1000, {2});
    CHECK_EQ(g_trace, 0x123456u);
    CHECK_EQ(m.c.depth, 0u);
    CHECK_EQ(m.c.r[13], kStackTop);
}
TEST_CASE(leaving) {
    Machine m;
    set_first(m);
    m.code.set(0x2000, [](A32Context& c, uint8_t*) { a32_leave(c); });       // what `top` calls through the table
    CHECK(!a32_run(m.c, nullptr, 0x1000, kA32HostKey));
    CHECK_EQ(g_trace, 1u);
    CHECK(m.c.leaving == 2 && m.c.depth == 0);
    CHECK(!a32_run(m.c, nullptr, 0x1000, kA32HostKey));                      // it stays away until somebody says otherwise
    a32_stay(m.c);
    m.code.set(0x2000, &middle);
    a32_forget(m.c);
    a32_call(m.c, nullptr, 0x1000, {0});
    CHECK_EQ(g_trace, 0x12356u);
}

// ---- down(r0) goes r0 times into itself, each third time by way of a function of the host, asks the console at every level, and counts the levels on its way up.
static uint32_t g_leave_at, g_ups, g_lost;
A32_FUNC(down) {
    switch (c.r[15]) {
        case 0x6010u: goto L_00006010;
    }
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    A32_STR(c.r[13] + 4, c.r[0]);
    A32_SVC(1u, 0x6008u);
    if (c.r[0] == 0) goto L_out;
    c.r[0] -= 1;
    if (c.r[0] % 3 == 0) A32_CALL_KEY(0x7000u, 0x6010u);
    else A32_CALL(down, 0x6000u, 0x6010u);
L_00006010: ;
    ++g_ups;
L_out: ;
    c.r[0] = A32_LDR(c.r[13] + 4);
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
static const A32Entry kDown[] = {{0x6000, &down}, {0x6010, &down}};
static const A32Module kDownModule = module_of("down", kDown);

static void through_the_host(A32Context& c, uint8_t* base) {
    const uint32_t back = c.r[14];
    uint32_t result = 0;
    if (!a32_call(c, base, 0x6000, {c.r[0]}, result)) { ++g_lost; return; }
    c.r[15] = back;
}
struct DownMachine : Machine {
    explicit DownMachine(uint32_t depth = 1u << 16) : Machine(depth) {
        code.attach(kDownModule);
        code.set(0x7000, &through_the_host);
        host.svc = [](A32Context& g, uint8_t*, uint32_t) { g_stack.look(); if (g.r[0] == g_leave_at) a32_leave(g); };
    }
};
TEST_CASE(leaving_at_each_depth) {
    DownMachine m;
    for (uint32_t at = 0; at <= 12; ++at) {
        g_leave_at = at;
        g_ups = g_lost = 0;
        m.c.r[0] = 12;
        CHECK(!a32_run(m.c, nullptr, 0x6000, kA32HostKey));
        CHECK(m.c.leaving == 2 && m.c.depth == 0 && m.c.run == 0);
        CHECK_EQ(g_ups, 0u);                                                // nobody went on
        CHECK_EQ(g_lost, (12 - at) / 3);                                    // the host passed 9, 6, 3 and 0 on: whoever did so on the way to `at` heard of it
        a32_stay(m.c);
        g_leave_at = ~0u;
        m.c.r[13] = kStackTop;
        CHECK_EQ(a32_call(m.c, nullptr, 0x6000, {12}), 12u);
        CHECK_EQ(g_ups, 12u);
    }
}

// ---- a callback of the host that leaves for whoever called the function that called the host. 5000 calls 5100, that the host, that 5200
static uint32_t g_marks;
A32_FUNC(whole) {
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    c.r[4] = c.r[13];
    A32_CALL_KEY(0x5100u, 0x5010u);
    g_marks = g_marks << 4 | 1;
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
A32_FUNC(part) {
    c.r[13] -= 16;
    A32_STR(c.r[13], c.r[14]);
    A32_CALL_KEY(0x7100u, 0x5110u);
    g_marks = g_marks << 4 | 2;
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 16;
    A32_RETURN(c.r[1]);
}
A32_FUNC(callback) {
    if (c.r[0]) { c.r[13] = c.r[4]; c.r[0] = 77; A32_JUMP(0x5010u); }
    c.r[0] = 55;
    A32_RETURN(c.r[14]);
}
TEST_CASE(callback_that_leaves) {
    Machine m;
    m.code.set(0x5000, &whole);
    m.code.set(0x5100, &part);
    m.code.set(0x5200, &callback);
    m.code.set(0x7100, [](A32Context& c, uint8_t* base) {
        const uint32_t back = c.r[14], place = c.r[15];
        uint32_t result = 0;
        if (!a32_call(c, base, 0x5200, {c.r[0]}, result)) { ++g_lost; return; }
        CHECK_EQ(c.r[15], place);
        CHECK_EQ(result, 55u);
        c.r[15] = back;
    });
    g_marks = g_lost = 0;
    CHECK_EQ(a32_call(m.c, nullptr, 0x5000, {0}), 55u);
    CHECK_EQ(g_marks, 0x21u);
    CHECK_EQ(a32_call(m.c, nullptr, 0x5000, {1}), 77u);
    CHECK_EQ(g_marks, 0x211u);                                              // `part` never went on
    CHECK_EQ(g_lost, 1u);
    CHECK_EQ(m.c.depth, 0u);
}

// ---- round and round. 8000 saves its place (8010 is behind that), asks the console, whose answer calls 8100, which calls 8200, which jumps back to the place: longjmp out
// of a callback, r4 times. The host's stack is the same each time.
static uint32_t g_saved;
A32_FUNC(tries) {
    switch (c.r[15]) {
        case 0x8010u: goto L_00008010;
        case 0x8020u: goto L_00008020;
    }
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    g_saved = c.r[13];
L_00008010: ;
    if (c.r[4]-- == 0) goto L_out;
    A32_SVC(2u, 0x8020u);
L_00008020: ;
    c.r[5] = 0xBAD;                                                         // the callback never comes back there
L_out: ;
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
A32_FUNC(tries_more) {
    c.r[13] -= 24;
    A32_CALL_KEY(0x8200u, 0x8110u);
    A32_RETURN(0xBAD0u);
}
A32_FUNC(gives_up) {
    g_stack.look();
    c.r[13] = g_saved;
    A32_JUMP(0x8010u);                                                      // r14 is still 0x8110, as after ldm r0, {.., sp, pc}
}
static const A32Entry kTries[] = {{0x8000, &tries}, {0x8010, &tries}, {0x8020, &tries}, {0x8100, &tries_more}, {0x8200, &gives_up}};
static const A32Module kTriesModule = module_of("tries", kTries);
TEST_CASE(longjmp_out_of_a_callback) {
    Machine m;
    m.code.attach(kTriesModule);
    m.host.svc = [](A32Context& c, uint8_t* base, uint32_t number) {
        CHECK_EQ(number, 2u);
        const A32Place place(c);
        uint32_t result = 0;
        CHECK(!a32_call(c, base, 0x8100, {}, result));
        CHECK(!place.here());
    };
    m.c.r[4] = 100000;
    m.c.r[5] = 5;
    m.c.r[14] = kA32HostKey;
    CHECK(a32_run(m.c, nullptr, 0x8000, kA32HostKey));
    CHECK_EQ(m.c.r[5], 5u);
    CHECK_EQ(m.c.r[4], ~0u);
    CHECK_EQ(m.c.r[13], kStackTop);
    CHECK_EQ(m.c.depth, 0u);
    std::printf("  %zu bytes of the host's stack between the first time and the last\n", g_stack.used());
    CHECK(g_stack.used() < 1024);
}

// ---- recursion: the same place is awaited many times, and the stack pointer says which one is meant. Each level calls the next; the last one returns for the level that r1 names.
static uint32_t g_level_sp[64], g_went_on;
A32_FUNC(level) {
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    A32_STR(c.r[13] + 4, c.r[0]);
    g_level_sp[c.r[0]] = c.r[13];
    if (c.r[0] == 0) { c.r[13] = g_level_sp[c.r[1]]; A32_JUMP(0x9010u); }
    c.r[0] -= 1;
    A32_CALL(level, 0x9000u, 0x9010u);
    c.r[0] = A32_LDR(c.r[13] + 4);
    ++g_went_on;
    c.r[2] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[2]);
}
TEST_CASE(recursion_and_the_stack_pointer) {
    Machine m;
    m.code.set(0x9000, &level);
    for (uint32_t to = 1; to <= 40; ++to) {
        g_went_on = 0;
        CHECK_EQ(a32_call(m.c, nullptr, 0x9000, {40, to}), 40u);
        CHECK_EQ(g_went_on, 41 - to);                                       // the levels below it are gone
        CHECK_EQ(m.c.depth, 0u);
    }
}

// ---- two functions that throw their frame away and go on in the other: A000 calls A100, which drops A000's frame and jumps to A200 with A000's return address, and so on.
A32_FUNC(state_a) {
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    c.r[6] = c.r[15] == 0xA000u ? 0xA200u : 0xA000u;                        // where to go next
    A32_CALL_KEY(0xA100u, 0xA010u);
    c.r[5] = 0xBAD;
    A32_RETURN(0xBAD0u);
}
A32_FUNC(next_state) {
    g_stack.look();
    c.r[14] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    if (c.r[4]-- == 0) A32_RETURN(c.r[14]);
    A32_JUMP(c.r[6]);
}
TEST_CASE(frames_thrown_away) {
    Machine m;
    m.code.set(0xA000, &state_a);
    m.code.set(0xA200, &state_a);
    m.code.set(0xA100, &next_state);
    m.c.r[4] = 100000;
    m.c.r[5] = 5;
    m.c.r[14] = kA32HostKey;
    CHECK(a32_run(m.c, nullptr, 0xA000, kA32HostKey));
    CHECK_EQ(m.c.r[5], 5u);
    CHECK_EQ(m.c.r[4], ~0u);
    CHECK_EQ(m.c.r[13], kStackTop);
    CHECK(g_stack.used() < 1024);
}

// ---- a way back over thousands of calls costs each of them one look, not one look at all of the others
static uint32_t g_top_sp;
A32_FUNC(dives) {
    if (c.r[0] == 0) { c.r[13] = g_top_sp; A32_JUMP(0xC010u); }
    c.r[13] -= 8;
    c.r[0] -= 1;
    A32_CALL(dives, 0xB000u, 0xB010u);
    c.r[5] = 0xBAD;
    A32_RETURN(0xBAD0u);
}
A32_FUNC(sends_divers) {
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    g_top_sp = c.r[13];
    while (c.r[4]--) {
        c.r[0] = 3000;
        A32_CALL(dives, 0xB000u, 0xC010u);
    }
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
TEST_CASE(far_returns) {
    Machine m;
    m.code.set(0xB000, &dives);
    m.code.set(0xC000, &sends_divers);
    m.c.r[4] = 500;
    m.c.r[5] = 5;
    m.c.r[14] = kA32HostKey;
    const auto start = std::chrono::steady_clock::now();
    CHECK(a32_run(m.c, nullptr, 0xC000, kA32HostKey));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("  500 times 3000 calls down and back at once: %.0f ms\n", ms);
    CHECK(ms < 700);                                                        // a few tens; well over a thousand when each looks at all
    CHECK_EQ(m.c.r[5], 5u);
    CHECK_EQ(m.c.depth, 0u);
}

// ---- an interrupt handler that goes over to the stack of the interrupted program, and uses longjmp there. IRQ mode's stack is the lower one, so by the numbers everything
// that the handler has waiting is thrown away; but the handler has not ended, and the interrupted code must not go on yet.
static uint32_t g_tries_left, g_handled;
A32_FUNC(handler) {
    switch (c.r[15]) {
        case 0xD010u: goto L_0000D010;
    }
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    a32_set_status(c, kModeSystem | kIrqOff, 1);
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    g_saved = c.r[13];
L_0000D010: ;
    if (g_tries_left) {
        --g_tries_left;
        c.r[13] -= 16;
        A32_CALL_KEY(0xD100u, 0xD020u);
    }
    ++g_handled;
    c.r[14] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    a32_set_status(c, kModeIrq | kIrqOff, 1);
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
A32_FUNC(throws_back) {
    c.r[13] = g_saved;
    A32_JUMP(0xD010u);
}
A32_FUNC(interrupted) {
    c.r[13] -= 8;
    A32_STR(c.r[13], c.r[14]);
    A32_POLL(1, 0xD210u);
    c.r[0] = g_handled;
    c.r[1] = A32_LDR(c.r[13]);
    c.r[13] += 8;
    A32_RETURN(c.r[1]);
}
static const A32Entry kHandler[] = {{0xD000, &handler}, {0xD010, &handler}, {0xD100, &throws_back}, {0xD200, &interrupted}};
static const A32Module kHandlerModule = module_of("handler", kHandler);
TEST_CASE(longjmp_inside_a_handler) {
    Machine m;
    m.code.attach(kHandlerModule);
    m.c.bank_r13_r14[kBankIrq][0] = kRam + 0x1000;
    m.host.poll = [](A32Context& c, uint8_t* base) {
        c.budget = 1;
        const A32Place place(c);
        const uint32_t link = c.r[15] + 4, sp = c.r[13], r14 = c.r[14];
        a32_enter_exception(c, kModeIrq, link, false);
        c.r[14] = kA32HostKey;
        CHECK(a32_run(c, base, 0xD000, kA32HostKey));
        CHECK(c.r[13] == kRam + 0x1000 && c.wall == 0);
        a32_exception_return(c, base, link - 4);
        CHECK(place.here() && c.r[13] == sp && c.r[14] == r14);
    };
    for (const uint32_t times : {0u, 1u, 5u}) {
        g_tries_left = times;
        g_handled = 0;
        m.c.budget = 1;
        CHECK_EQ(a32_call(m.c, nullptr, 0xD200), 1u);
        CHECK_EQ(g_tries_left, 0u);
        CHECK_EQ(m.c.depth, 0u);
    }
}

// ---- arguments: four in registers, the rest on the stack, which is a multiple of eight at the call
A32_FUNC(digits) {
    CHECK_EQ(c.r[13] & 7, 0u);
    c.r[4] = c.r[11] = 0;                                                   // not as it should, and the host has them back all the same
    c.r[0] = c.r[0] * 100000 + c.r[1] * 10000 + c.r[2] * 1000 + c.r[3] * 100 + A32_LDR(c.r[13]) * 10 + A32_LDR(c.r[13] + 4);
    c.r[1] = 99;
    A32_RETURN(c.r[14]);
}
TEST_CASE(arguments) {
    Machine m;
    m.code.set(0xE000, &digits);
    for (const uint32_t sp : {kStackTop, kStackTop - 4}) {
        m.c.r[13] = sp;
        m.c.r[4] = 4;
        m.c.r[11] = 11;
        m.c.r[15] = 0x1234;
        CHECK_EQ(a32_call(m.c, nullptr, 0xE000, {1, 2, 3, 4, 5, 6}), 123456u);
        CHECK(m.c.r[1] == 99 && m.c.r[13] == sp && m.c.r[4] == 4 && m.c.r[11] == 11 && m.c.r[15] == 0x1234);
    }
}

// ---- a C++ exception of the host, from the middle of nested runs
TEST_CASE(host_exceptions) {
    DownMachine m;
    g_leave_at = ~0u;
    m.host.svc = [](A32Context& g, uint8_t*, uint32_t) { if (g.r[0] == 2) throw std::runtime_error("enough"); };
    bool caught = false;
    m.c.r[0] = 12;
    m.c.fpscr = 0x00C00000;                                                 // the guest rounds towards zero
    try { a32_run(m.c, nullptr, 0x6000, kA32HostKey); } catch (const std::runtime_error&) { caught = true; }
    CHECK(caught && m.c.depth == 0 && m.c.run == 0 && m.c.leaving == 0);
    volatile float one = 1, three = 3;
    volatile float third = one / three;
    CHECK(third > 0.33333332f);                                             // the host rounds to the nearest again
    m.host.svc = [](A32Context&, uint8_t*, uint32_t) {};
    m.c.r[13] = kStackTop;
    g_ups = 0;
    CHECK_EQ(a32_call(m.c, nullptr, 0x6000, {12}), 12u);
    CHECK_EQ(g_ups, 12u);
}
TEST_CASE(modes) {
    A32Core core;
    A32Context& c = core.c;
    CHECK_EQ(a32_status(c), 0x1Fu);
    c.r[13] = 0x100;
    c.r[14] = 0x200;
    c.n = 1;
    a32_set_status(c, 0x92, 1);                                             // msr cpsr_c, #0x92
    CHECK_EQ(c.mode, 0x92u);
    CHECK_EQ(c.r[13], 0u);
    c.r[13] = 0x300;
    CHECK_EQ(a32_user_register(c, 13), 0x100u);
    a32_set_status(c, 0x1F, 1);
    CHECK_EQ(c.r[13], 0x100u);
    c.r[8] = 8;
    a32_enter_exception(c, kModeIrq, 0x1234, true);
    CHECK(c.r[13] == 0x300 && c.r[14] == 0x1234 && c.mode == (kModeIrq | kIrqOff));
    CHECK_EQ(a32_saved_status(c), 0x8000003Fu);
    c.n = 0;
    a32_exception_return(c, nullptr, 0x5678);
    CHECK(c.r[15] == 0x5679 && c.n == 1 && c.mode == kModeSystem && c.r[13] == 0x100 && c.r[14] == 0x200);
    a32_enter_exception(c, kModeFiq, 0, false);
    CHECK(c.r[8] == 0 && a32_user_register(c, 8) == 8 && (c.mode & kFiqOff));
}
TEST_CASE(memory) {
    A32Core core;
    A32Context& c = core.c;
    std::vector<uint8_t> page(kA32PageBytes);
    std::vector<uint8_t*> pages(kA32Pages);
    pages[0] = pages[2] = page.data();
    c.read_pages = c.write_pages = pages.data();
    uint8_t* const base = nullptr;
    A32_STR(0x8003, 0x44332211);                                            // the low bits of a store do not count
    CHECK_EQ(A32_LDR(0x0), 0x44332211u);
    CHECK_EQ(A32_LDR(0x1), 0x11443322u);
    CHECK_EQ(A32_LDRH(0x1), 0x11000022u);                                   // the halfword 0x2211, rotated by 8
    CHECK_EQ(A32_LDRSH(0x3), 0x44u);
    uint32_t q = 0, carry = 1;
    CHECK(a32_qadd(0x7FFFFFFF, 1, q) == 0x7FFFFFFF && q == 1);
    CHECK(a32_lsr_c(0x80000000, 32, carry) == 0 && carry == 1);
    CHECK(a32_lsl_c(1, 33, carry) == 0 && carry == 0);
    const A32Sum s = a32_sub(5, 5);
    CHECK(s.value == 0 && s.carry == 1 && s.overflow == 0);
}

TEST_MAIN_BEGIN
RUN(ways_back);
RUN(leaving);
RUN(leaving_at_each_depth);
RUN(callback_that_leaves);
RUN(longjmp_out_of_a_callback);
RUN(recursion_and_the_stack_pointer);
RUN(frames_thrown_away);
RUN(far_returns);
RUN(longjmp_inside_a_handler);
RUN(arguments);
RUN(host_exceptions);
RUN(modes);
RUN(memory);
TEST_MAIN_END
