// What the ARM11 has around its arithmetic, interpreted, with the numbers worked out by hand: hints, changes of mode, the two instructions of exception handlers, the thread pointer,
// barriers, exclusive accesses at addresses that the processor refuses, both halves of a double register, and what it is told in vain. The arithmetic is in the tests of the
// recompiler, which guests.cmake runs through the interpreter too.
#include "guest.hpp"

#include "nue_legacy/arm/a32/media.h"

using namespace interp_test;

constexpr uint32_t kSupervisorStack = kRam + 0x9000, kIrqStack = kRam + 0xA000;

struct Arm11 : Guest {
    static inline int polls, returns;
    static inline uint32_t place;
    Arm11() : Guest(Isa::V6K) {
        polls = returns = 0;
        host.poll = [](A32Context& g, uint8_t*) { ++polls; place = g.r[15]; g.budget = INT32_MAX; };
        host.status_changed = [](A32Context& g) { g.budget = 0; };                                         // as a console does that has an interrupt waiting
        host.exception_return = [](A32Context&, uint8_t*) { ++returns; };
        c.bank_r13_r14[kBankSupervisor][0] = kSupervisorStack;
        c.bank_r13_r14[kBankIrq][0] = kIrqStack;
        c.budget = INT32_MAX;
    }
    // One word and the way back, in system mode or another one. The registers stay for the next.
    bool run(uint32_t w, bool thumb = false, uint32_t until = kA32HostKey) {
        put([&](A32Asm& a) { if (thumb) { a.half(w); a.t_bx(14); } else { a.word(w); a.bx(14); } });
        c.r[14] = kA32HostKey;
        return a32_run(c, base, kCode | uint32_t(thumb), until) && c.depth == 0;
    }
};

TEST_CASE(hints) {
    for (const uint32_t w : {0xE320F001u, 0xE320F002u, 0xE320F003u}) {                                      // yield, wfe, wfi: the console is asked before the next instruction
        Arm11 g;
        CHECK(g.run(w));
        CHECK(Arm11::polls == 1 && Arm11::place == kCode + 4);
    }
    Arm11 g;
    for (const uint32_t w : {0xE320F004u, 0xE320F000u, 0xF1010000u}) CHECK(g.run(w));                       // sev, nop, setend le
    CHECK(g.run(0xB650, true));
    CHECK_EQ(Arm11::polls, 0);
    CHECK(g.run(0x0320F002));                                                                               // wfeeq, and Z is 0
    CHECK_EQ(Arm11::polls, 0);
}

TEST_CASE(modes) {
    Arm11 g;
    CHECK(g.run(0xF10C00C0));                                                                               // cpsid if
    CHECK_EQ(g.c.mode, 0xDFu);
    CHECK(Arm11::polls == 1 && Arm11::place == kCode + 4);
    CHECK(g.run(0xF1080080));                                                                               // cpsie i
    CHECK_EQ(g.c.mode, 0x5Fu);
    CHECK(g.run(0xB671, true));                                                                             // cpsid f
    CHECK(g.run(0xB662, true));                                                                             // cpsie i
    CHECK_EQ(g.c.mode, 0x5Fu);
    const uint32_t sp = g.c.r[13];
    g.c.bank_r13_r14[kBankSupervisor][1] = kA32HostKey;
    CHECK(g.run(0xF10E0093));                                                                               // cpsid i, #0x13: sp and lr are other registers behind it
    CHECK_EQ(g.c.mode, 0xD3u);
    CHECK_EQ(g.c.r[13], kSupervisorStack);
    CHECK_EQ(g.c.bank_r13_r14[kBankUser][0], sp);

    Arm11 user;
    user.c.mode = kModeUser;
    CHECK(user.run(0xF10E0093));                                                                            // nothing in user mode
    CHECK(user.c.mode == kModeUser && Arm11::polls == 0);
}

// An interrupt as programs handle it that let others in: the return state onto the supervisor's stack, and back from there.
TEST_CASE(exceptions) {
    for (const bool thumb : {false, true}) {
        Arm11 g;
        g.c.n = g.c.v = g.c.q = 1;
        g.c.z = g.c.c = 0;
        g.c.ge = 9;
        const uint32_t home = kA32HostKey | uint32_t(thumb), sp = g.c.r[13];
        g.put([](A32Asm& a) {
            a.word(0xF96D0513);                                 // srsdb sp!, #0x13
            a.word(0xF1020013);                                 // cps #0x13
            a.dp(MOV, 0, 0, imm(0), true);                      // other flags
            a.word(0xF8BD0A00);                                 // rfeia sp!
        });
        a32_enter_exception(g.c, kModeIrq, kA32HostKey, thumb);
        CHECK(a32_run(g.c, g.base, kCode, home));
        CHECK_EQ(g.word(kSupervisorStack - 8), kA32HostKey);
        CHECK_EQ(g.word(kSupervisorStack - 4), 0x9809001Fu | (thumb ? 0x20u : 0u));                         // N, V, Q, GE 9, system mode
        CHECK(g.c.n == 1 && g.c.z == 0 && g.c.c == 0 && g.c.v == 1 && g.c.q == 1 && g.c.ge == 9 && g.c.mode == kModeSystem);
        CHECK(g.c.r[15] == home && g.c.r[13] == sp && Arm11::returns == 1);
        CHECK_EQ(g.c.bank_r13_r14[kBankSupervisor][0], kSupervisorStack);
        CHECK_EQ(g.c.bank_r13_r14[kBankIrq][0], kIrqStack);
    }
}

TEST_CASE(coprocessors) {
    Arm11 g;
    static uint32_t written[7];
    static int barriers;
    barriers = 0;
    g.host.coprocessor_write = [](A32Context&, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t v) {
        if (a32_barrier(cp, op1, crn, crm, op2)) { ++barriers; return; }
        const uint32_t all[] = {cp, op1, crn, crm, op2, v};
        std::copy(std::begin(all), std::end(all), written);
    };
    g.host.coprocessor_read = [](A32Context&, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) { return cp << 20 | op1 << 16 | crn << 12 | crm << 8 | op2; };
    g.c.tls = 0x12345678;
    CHECK(g.run(0xEE1D0F70));                                                                               // mrc p15, 0, r0, c13, c0, 3: the thread's own memory, and the console is not asked
    CHECK_EQ(g.c.r[0], 0x12345678u);
    CHECK(g.run(0xEE1D0F50));                                                                               // mrc p15, 0, r0, c13, c0, 2
    CHECK_EQ(g.c.r[0], 0x00F0D002u);
    g.c.r[1] = 77;
    CHECK(g.run(0xEE071FBA));                                                                               // mcr p15, 0, r1, c7, c10, 5
    CHECK_EQ(barriers, 1);
    CHECK(g.run(0xEE4D1F50));                                                                               // mcr p15, 2, r1, c13, c0, 2
    const uint32_t wanted[] = {15, 2, 13, 0, 2, 77};
    CHECK(std::equal(std::begin(wanted), std::end(wanted), written));
}

TEST_CASE(refusals) {
    Arm11 g;
    const auto stops = [&](uint32_t w, A32Stop why, uint32_t what, bool thumb = false) {
        Guest::last = {};
        CHECK(!g.run(w, thumb));
        a32_stay(g.c);
        const auto& s = Guest::last;
        if (s.times != 1 || s.why != why || s.address != kCode || s.what != what) std::printf("  %08x: %d stops, %s %08x, %08x\n", w, s.times, a32_stop_name(s.why), s.address, s.what);
        CHECK(s.times == 1 && s.why == why && s.address == kCode && s.what == what);
    };
    g.c.r[1] = kData + 2;
    stops(0xE1910F9F, A32Stop::BadAlignment, kData + 2);                                                    // ldrex r0, [r1]
    g.c.r[1] = kData + 4;
    stops(0xE1B14F9F, A32Stop::BadAlignment, kData + 4);                                                    // ldrexd r4, r5, [r1]
    stops(0xF1010200, A32Stop::Unimplemented, 0xF1010200);                                                  // setend be, in both states
    stops(0xB658, A32Stop::Unimplemented, 0xB658, true);
    stops(0xE7F000F0, A32Stop::Undefined, 0xE7F000F0);                                                      // the undefined instruction
    stops(0xDE00, A32Stop::Undefined, 0xDE00, true);
    stops(0xF57FF05F, A32Stop::Undefined, 0xF57FF05F);                                                      // dmb: a later processor's
    g.c.r[0] = 5;
    CHECK(g.run(0x07F000F0));                                                                               // when its condition fails nothing happens
    CHECK_EQ(g.c.r[0], 5u);
}

// vmov.32 with a half of a double register: the lower one, and the upper one, which the recompiler's table does not have.
TEST_CASE(halves_of_doubles) {
    Arm11 g;
    g.c.dw[3] = 0x1111111122222222;
    g.c.r[0] = 0x33333333;
    CHECK(g.run(0xEE230B10));                                                                               // vmov.32 d3[1], r0
    CHECK_EQ(g.c.dw[3], 0x3333333322222222ull);
    g.c.r[0] = 0x44444444;
    CHECK(g.run(0xEE030B10));                                                                               // vmov.32 d3[0], r0
    CHECK_EQ(g.c.dw[3], 0x3333333344444444ull);
    CHECK(g.run(0xEE332B10));                                                                               // vmov.32 r2, d3[1]
    CHECK(g.run(0xEE131B10));                                                                               // vmov.32 r1, d3[0]
    CHECK(g.c.r[2] == 0x33333333 && g.c.r[1] == 0x44444444);
}

TEST_MAIN_BEGIN
RUN(hints);
RUN(modes);
RUN(exceptions);
RUN(coprocessors);
RUN(refusals);
RUN(halves_of_doubles);
TEST_MAIN_END
