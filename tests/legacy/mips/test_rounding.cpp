// The border between the guest's rounding mode and the host's (nue_legacy/mips/rounding.hpp), on code written by hand as nue_mips_recomp has to write it.
#define MIPS_CONTEXT ::nue::legacy::mips::Vr4300Context
#define MIPS_MEMORY ::nue::legacy::mips::FlatBigEndianMemory
#include "nue_legacy/mips/recomp.h"

#include "nue_legacy/mips/abi.hpp"
#include "nue_test.h"

#include <cstring>
#include <vector>

struct N64Env { using Context = Vr4300Context; using Memory = FlatBigEndianMemory; static constexpr Abi abi = Abi::o32; };

static uint32_t bits(float v) { uint32_t b; std::memcpy(&b, &v, 4); return b; }
// 1 + 2^-30 and -(1 + 2^-30): which neighbour of 1 it becomes tells the mode. Volatile, so that the sum is made where it is written.
static volatile float g_one = 1.0f, g_little = 0x1p-30f, g_smallest = 0x1p-126f, g_half = 0.5f;
static float sum() { const float a = g_one, b = g_little; volatile float r = a + b; return r; }
static float negative_sum() { const float a = -g_one, b = -g_little; volatile float r = a + b; return r; }
static float too_small() { const float a = g_smallest, b = g_half; volatile float r = a * b; return r; }

struct Seen { uint32_t sum, negative_sum, too_small; };
static Seen look() { return {bits(sum()), bits(negative_sum()), bits(too_small())}; }
static const Seen kUsual = {0x3F800000, 0xBF800000, 0x00400000};
static bool same(const Seen& a, const Seen& b) { return a.sum == b.sum && a.negative_sum == b.negative_sum && a.too_small == b.too_small; }

static Seen g_before, g_in_host, g_after, g_in_syscall;
static void host_function() { g_in_host = look(); }

// ctc1 a0; look; jal host_function; look; syscall; ctc1 zero
MIPS_DECLARE(sub_2000)
MIPS_FUNC(sub_2000) {
    ctx.fcr31 = lo32(ctx.r[4]);
    guest_rounding_changed(ctx);
    g_before = look();
    const uint32_t back = lo32(ctx.r[31]);
    set32(ctx.r[31], 0x2010u);
    MIPS_CALL_INDIRECT(0x3000u, 0x2010)
    MIPS_SYSCALL(0x2010, 0, 0x2014)
    g_after = look();
    MIPS_RETURN(back)
}

class TestHost final : public Host<Vr4300Context> {
public:
    TestHost() { table.set(0x2000, sub_2000); table.set(0x3000, &guest_function<N64Env, &host_function>); }
    FunctionTable<Vr4300Context> table{FlatBigEndianMemory::code_mask};
    void run(Vr4300Context& ctx, uint8_t* base, uint32_t until) override { table.run(ctx, base, until); }
    void checkpoint(Vr4300Context&, uint8_t*) override {}
    void syscall(Vr4300Context&, uint8_t*, uint32_t, uint32_t) override { g_in_syscall = look(); }
};

static void with(uint32_t fcr31, const Seen& expected) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    Vr4300Context ctx;
    host.table.attach(ctx);
    ctx.host = &host;
    set32(ctx.r[29], 0x8000);
    call_guest<N64Env>(ctx, memory.data(), 0x2000u, fcr31);
    CHECK(same(g_before, expected));
    CHECK(same(g_in_host, kUsual));
    CHECK(same(g_in_syscall, kUsual));
    CHECK(same(g_after, expected));
    CHECK(same(look(), kUsual));                                   // call_guest gave the host its mode back
}

TEST_CASE(nearest) { with(0, kUsual); }
TEST_CASE(towards_zero) { with(1, {0x3F800000, 0xBF800000, 0x00400000}); }
TEST_CASE(up) { with(2, {0x3F800001, 0xBF800000, 0x00400000}); }
TEST_CASE(down) { with(3, {0x3F800000, 0xBF800001, 0x00400000}); }
// FS is the business of the operations (ops/fpu.hpp, test_fpu_ops.cpp): the host keeps its small numbers, on every processor
TEST_CASE(small_results_are_left_to_the_operations) {
    with(kFcr31Flush, kUsual);
    with(kFcr31Flush | 2, {0x3F800001, 0xBF800000, 0x00400000});
}
// From one mode to another without the usual one between them, and with everything else in fcr31 set
TEST_CASE(every_change) {
    for (uint32_t from = 0; from < 4; ++from) for (uint32_t to = 0; to < 4; ++to) {
        set_float_modes(from | 0xFFFFFFFCu);
        set_float_modes(to | 0x0180F07Cu);
        const Seen seen = look();
        set_float_modes(0);
        CHECK(same(seen, {to == 2 ? 0x3F800001u : 0x3F800000u, to == 3 ? 0xBF800001u : 0xBF800000u, 0x00400000}));
        CHECK(same(look(), kUsual));
    }
}
TEST_CASE(contexts_without_modes) { CHECK(!chooses_rounding<R3000Context> && !chooses_rounding<R5900Context> && chooses_rounding<AllegrexContext>); }

TEST_MAIN_BEGIN
RUN(nearest);
RUN(towards_zero);
RUN(up);
RUN(down);
RUN(small_results_are_left_to_the_operations);
RUN(every_change);
RUN(contexts_without_modes);
TEST_MAIN_END
