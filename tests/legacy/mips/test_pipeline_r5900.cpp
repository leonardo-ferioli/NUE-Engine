// The Emotion Engine's whole numbers. Its answers are on record: the lines quoted here are of ps2autotests, tests/cpu/ee/{alu,lsu,muldiv,branchdelay}.expected (commit 97469ffb; ISC, copyright (c) 2014 ps2autotests
// project contributors). A register prints there as four words, the highest first, and starts as 0000133a 00001339 00001338 00001337.
#include "pipeline_r5900.h"

#include "mips/pipeline_checks.hpp"

using namespace nue::legacy::mips::test;

struct EeEnv { using Context = R5900Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi64; };
using Machine = PipelineMachine<EeEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_pipeline_r5900 "/pipeline_r5900.nmp";
static constexpr uint64_t kUpper = 0x0000133A00001339ull, kLower = 0x0000133800001337ull;

TEST_CASE(shared_functions) {
    Machine m(kGuest, ee_module);
    check_basics(m);
    check_delay_slots(m);
    check_unaligned(m);
    check_long_jump(m);
    check_calls_to_the_host(m);
}
TEST_CASE(recorded_delay_slots) { Machine m(kGuest, ee_module); check_recorded_delay_slots(m, true); }

// The upper half of a register survives everything that is not a 128-bit operation.
static uint64_t result(Machine& m, const char* name, uint64_t a, uint64_t b = 0, uint64_t before = kLower) {
    m.ctx.r[2].u64[0] = before;
    m.ctx.r[2].u64[1] = kUpper;
    call_guest<EeEnv>(m.ctx, m.base(), m[name], a, b);
    CHECK(m.ctx.r[2].u64[1] == kUpper);
    return m.ctx.r[2].u64[0];
}

TEST_CASE(arithmetic) {
    Machine m(kGuest, ee_module);
    const uint64_t minus = ~uint64_t(0);
    // "addu -1, 1: ... 00000000 00000000", "daddu -1, 1", "dsra32 -1, 1: 0000133a 00001339 ffffffff ffffffff"
    CHECK(result(m, "op_addu", minus, 1) == 0);
    CHECK(result(m, "op_addu", 0x7FFFFFFF, 1) == 0xFFFFFFFF80000000ull);
    CHECK(result(m, "op_addu", 0x100000005ull, 0x100000006ull) == 11);
    CHECK(result(m, "op_daddu", 0x7FFFFFFF, 1) == 0x80000000ull);
    CHECK(result(m, "op_daddu", minus, 1) == 0);
    // "movn 1, 0: ... 00000000 00001337", "movn -1, 1: ... ffffffff ffffffff", "movz 1, 0: ... 00000000 00000001"
    CHECK(result(m, "op_movn", 1, 0, 0x1337) == 0x1337);
    CHECK(result(m, "op_movn", minus, 1, 0x1337) == minus);
    CHECK(result(m, "op_movz", 1, 0, 0x1337) == 1);
    CHECK(result(m, "op_movz", minus, 1, 0x1337) == 0x1337);
    CHECK(result(m, "op_movz", 1, 0x100000000ull, 0x1337) == 0x1337);    // 64 bits are compared with zero
    // "slt -1, 1: ... 00000001", "sltu -1, 1: ... 00000000"
    CHECK(result(m, "op_slt", minus, 1) == 1);
    CHECK(result(m, "op_sltu", minus, 1) == 0);
    CHECK(result(m, "op_slt", 0x80000000ull, 0) == 0);
    CHECK(result(m, "op_or", 0x100000000ull, 0) == 0x100000000ull);
    // Unlike the VR4300, sra and srav look at the low word only.
    CHECK(result(m, "op_sra_4", 0x0000000F80000000ull) == 0xFFFFFFFFF8000000ull);
    CHECK(result(m, "op_srav", 0x0000000F80000000ull, 36) == 0xFFFFFFFFF8000000ull);
    CHECK(result(m, "op_srl_4", 0x0000000F80000000ull) == 0x08000000);
    CHECK(result(m, "op_dsrl_4", 0x0000000F80000000ull) == 0xF8000000ull);
    CHECK(result(m, "op_dsra32_0", minus) == minus);
    CHECK(result(m, "op_add", 1, 2) == 3);
    CHECK(result(m, "op_add", 0x7FFFFFFF, 1) == kLower);                 // raises, and writes nothing
    CHECK_EQ(m.overflows.size(), size_t(1));
}

TEST_CASE(loads) {
    Machine m(kGuest, ee_module);
    const uint32_t data = Machine::kData;
    const uint32_t pattern[4] = {0x23456789, 0xABCDEF01, 0xBEEFDEAD, 0xC0DEC0DE};
    for (uint32_t k = 0; k < 4; ++k) m.write<uint32_t>(data + 4 * k, pattern[k]);
    const auto load = [&](const char* name, uint64_t before = kLower) { return result(m, name, data, 0, before); };
    CHECK(load("load_lb_0") == 0xFFFFFFFFFFFFFF89ull);                   // "lb +0: 0000133a 00001339 ffffffff ffffff89"
    CHECK(load("load_lbu_0") == 0x89);
    CHECK(load("load_lh_0") == 0x6789);
    CHECK(load("load_lhu_0") == 0x6789);
    CHECK(load("load_lw_0") == 0x23456789);
    CHECK(load("load_lwu_0") == 0x23456789);
    CHECK(load("load_ld_0") == 0xABCDEF0123456789ull);
    CHECK(load("load_lwl_0") == 0xFFFFFFFF89001337ull);                  // "lwl +0: 0000133a 00001339 ffffffff 89001337"
    CHECK(load("load_lwr_0") == 0x23456789);                             // "lwr +0: 0000133a 00001339 00000000 23456789"
    CHECK(load("load_lwl_1") == 0x67891337);                             // "lwl +1: 0000133a 00001339 00000000 67891337"
    CHECK(load("load_lwr_1") == 0x0000133800234567ull);                  // "lwr +1: 0000133a 00001339 00001338 00234567"
    CHECK(load("load_ldl_0") == 0x8900133800001337ull);                  // "ldl +0: 0000133a 00001339 89001338 00001337"
    CHECK(load("load_ldr_0") == 0xABCDEF0123456789ull);
    CHECK(load("load_ldl_1") == 0x6789133800001337ull);                  // "ldl +1: 0000133a 00001339 67891338 00001337"
    CHECK(load("load_ldr_1") == 0x00ABCDEF01234567ull);                  // "ldr +1: 0000133a 00001339 00abcdef 01234567"
    const uint64_t loaded_word = 0xFFFFFFFFABCD4321ull;                  // the first group of lines: the register as lui and ori leave it
    CHECK(load("load_lwl_0", loaded_word) == 0xFFFFFFFF89CD4321ull);     // "lwl +0: 0000133a 00001339 ffffffff 89cd4321"
    CHECK(load("load_lwl_1", loaded_word) == 0x67894321);                // "lwl +1: 0000133a 00001339 00000000 67894321"
    CHECK(load("load_lwr_1", loaded_word) == 0xFFFFFFFFAB234567ull);     // "lwr +1: 0000133a 00001339 ffffffff ab234567"
    CHECK(load("load_ldl_0", loaded_word) == 0x89FFFFFFABCD4321ull);     // "ldl +0: 0000133a 00001339 89ffffff abcd4321"
    CHECK(load("load_ldr_1", loaded_word) == 0xFFABCDEF01234567ull);     // "ldr +1: 0000133a 00001339 ffabcdef 01234567"
}

TEST_CASE(the_divider) {
    Machine m(kGuest, ee_module);
    check_division(m);
    // The second pair of registers is not touched, and 32-bit results are sign extended:
    // "div -53, 0: H: ffffffffffffffcb 23456789abcdef01 L: 0000000000000001 456789abcdef0123", "divu -1, 1: H: 0000000000000000 23456789abcdef01 L: ffffffffffffffff 456789abcdef0123"
    const uint64_t hi1 = 0x23456789ABCDEF01ull, lo1 = 0x456789ABCDEF0123ull;
    m.ctx.hi.u64[1] = hi1;
    m.ctx.lo.u64[1] = lo1;
    m.call("div", -53, 0);
    CHECK(m.ctx.hi.u64[0] == 0xFFFFFFFFFFFFFFCBull && m.ctx.lo.u64[0] == 1);
    m.call("divu", -1, 1);
    CHECK(m.ctx.hi.u64[0] == 0 && m.ctx.lo.u64[0] == ~uint64_t(0));
    // "mthi C_GARBAGE1: ... H: 0000133800001337 23456789abcdef01", "mfhi 0: 0000133a 00001339 01234567 89abcdef"
    call_guest<EeEnv>(m.ctx, m.base(), m["op_mthi"], kLower, uint64_t(0x123456789ABCDEF0ull));
    CHECK(m.ctx.hi.u64[0] == kLower && m.ctx.lo.u64[0] == 0x123456789ABCDEF0ull);
    m.ctx.hi.u64[0] = 0x0123456789ABCDEFull;
    CHECK(result(m, "op_mfhi", 0) == 0x0123456789ABCDEFull);
    CHECK(m.ctx.r[3].u64[0] == 0x123456789ABCDEF0ull);
    CHECK(m.ctx.hi.u64[1] == hi1 && m.ctx.lo.u64[1] == lo1);
}

TEST_CASE(control) {
    Machine m(kGuest, ee_module);
    CHECK_EQ(m.call<uint64_t>("total", uint64_t(300)), uint64_t(45150));
    CHECK_EQ(lo32(m.ctx.r[29]), Machine::kStack);
    check_traps<uint64_t, int64_t>(m);
    CHECK_EQ(m.call("equal", uint64_t(5), uint64_t(5)), 1u);
    CHECK_EQ(m.call("equal", uint64_t(5), uint64_t(0x100000005ull)), 0u);

    // bc0f: the line comes up at an event, while the guest does nothing but ask.
    Event done([&](uint64_t) { m.cop0_registers[32] = 1; });
    m.clock.after(done, 1000);
    CHECK_EQ(m.call("wait_condition"), 3u);
    CHECK(m.clock.now() >= done.when() && m.clock.now() < done.when() + 20);

    m.cop0_registers[9] = 0x80000000;
    CHECK_EQ(m.call("interrupts"), 0x80000000u);
    CHECK(m.ctx.r[2].u64[0] == 0xFFFFFFFF80000000ull);
    CHECK_EQ(m.coprocessor.size(), size_t(2));
    CHECK_EQ(m.coprocessor[0].code, 0x42000039u);
    CHECK_EQ(m.coprocessor[1].code, 0x42000038u);
    CHECK_EQ(m.coprocessor[1].pc, m["interrupts"] + 4);
}

TEST_MAIN_BEGIN
RUN(shared_functions);
RUN(recorded_delay_slots);
RUN(arithmetic);
RUN(loads);
RUN(the_divider);
RUN(control);
TEST_MAIN_END
