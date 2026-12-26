// The run time without the recompiler: functions written by hand as the tool writes them. Modes, exceptions, and the guest going elsewhere than back to its caller.
#define A32_ARCH 4
#define A32_MODEL Pages
#include "nue_legacy/arm/a32/code.h"
#include "nue_test.h"

using namespace nue::legacy::arm;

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

struct Machine {
    A32Code code;
    A32Core core;
    Machine() {
        code.set(0x1000, &top);
        code.set(0x2000, &middle);
        code.set(0x3000, &leaf);
        code.set(0x4000, &tail);
        core.c.code = &code;
        core.c.r[13] = 0x8000;
    }
};

TEST_CASE(ways_back) {
    Machine m;
    a32_call(m.core.c, nullptr, 0x1000, {0});
    CHECK_EQ(g_trace, 0x12356u);
    a32_call(m.core.c, nullptr, 0x1000, {1});
    CHECK_EQ(g_trace, 0x1236u);                                             // middle never went on
    a32_call(m.core.c, nullptr, 0x1000, {2});
    CHECK_EQ(g_trace, 0x123456u);
    CHECK_EQ(m.core.c.depth, 0u);
    CHECK_EQ(m.core.c.r[13], 0x8000u);
}
TEST_CASE(leaving) {
    Machine m;
    m.code.set(0x2000, [](A32Context& c, uint8_t*) { a32_leave(c); });         // what `top` calls through the table
    CHECK(!a32_run(m.core.c, nullptr, 0x1000, kA32HostKey));
    CHECK_EQ(g_trace, 1u);
    CHECK_EQ(m.core.c.depth, 0u);
    a32_stay(m.core.c);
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
RUN(modes);
RUN(memory);
TEST_MAIN_END
