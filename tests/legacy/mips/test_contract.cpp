// The contract between generated code, the function table and the bridge, on code written by hand exactly as nue_mips_recomp has to write it (include/nue_legacy/mips/recomp.h): calls, calls through a
// pointer, a function left without returning, a function entered in the middle, checkpoints, and host functions with their arguments.
#define MIPS_CONTEXT ::nue::legacy::mips::R3000Context
#define MIPS_CHECKED_RETURNS
#include "nue_legacy/mips/recomp.h"

#include "nue_legacy/mips/abi.hpp"
#include "nue_legacy/mips/clock.hpp"
#include "nue_test.h"

#include <vector>

struct FlatEnv { using Context = R3000Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::o32; };

// ---------------------------------------------------------------------------------------------------- the "generated" code
MIPS_DECLARE(sub_1000)
MIPS_DECLARE(sub_1100)
MIPS_DECLARE(sub_1200)
MIPS_DECLARE(sub_1300)
MIPS_DECLARE(sub_1400)
MIPS_DECLARE(sub_1500)
MIPS_DECLARE(sub_1600)

// int f(int n) { return g(n) + 1; }        with g through the pointer in a1
MIPS_FUNC(sub_1000) {
    MIPS_ENTER(0x1000)
    set32(ctx.r[29], lo32(ctx.r[29]) - 24u);                       // 1000: addiu sp, sp, -24
    MIPS_RAM_STORE_U32(lo32(ctx.r[29]) + 20u, lo32(ctx.r[31]));    // 1004: sw ra, 20(sp)
    {                                                              // 1008: jalr a1 ; nop
        const uint32_t target = lo32(ctx.r[5]);
        set32(ctx.r[31], 0x1010u);
        MIPS_CALL_INDIRECT(target, 0x1010)
    }
loc_1010:
    set32(ctx.r[2], lo32(ctx.r[2]) + 1u);                          // 1010: addiu v0, v0, 1
    set32(ctx.r[31], MIPS_RAM_LOAD_U32(lo32(ctx.r[29]) + 20u));    // 1014: lw ra, 20(sp)
    set32(ctx.r[29], lo32(ctx.r[29]) + 24u);                       // 101C: (slot of) jr ra
    MIPS_RETURN(lo32(ctx.r[31]))
    MIPS_RESUME_BEGIN MIPS_RESUME_CASE(1010) MIPS_RESUME_END
}

// int g(int n) { return n * 2; }
MIPS_FUNC(sub_1100) {
    MIPS_ENTER(0x1100)
    set32(ctx.r[2], lo32(ctx.r[4]) << 1);
    MIPS_RETURN(lo32(ctx.r[31]))
    MIPS_RESUME_BEGIN MIPS_RESUME_END
}

// Leaves without returning: goes to 0x1010 with the stack of the caller's caller, as longjmp does.
MIPS_FUNC(sub_1200) {
    MIPS_ENTER(0x1200)
    set32(ctx.r[2], 100u);
    MIPS_RETURN(lo32(ctx.r[6]))                                    // jr a2
    MIPS_RESUME_BEGIN MIPS_RESUME_END
}

// for (; a0 != 0; --a0) ++v0;               with a checkpoint on the way back
MIPS_FUNC(sub_1300) {
    MIPS_ENTER(0x1300)
    set32(ctx.r[2], 0u);
loc_1304:
    if (lo32(ctx.r[4]) == 0u) goto loc_1318;
    set32(ctx.r[2], lo32(ctx.r[2]) + 1u);
    set32(ctx.r[4], lo32(ctx.r[4]) - 1u);
    MIPS_CHECKPOINT(0x1304, 5)
    goto loc_1304;
loc_1318:
    MIPS_RETURN(lo32(ctx.r[31]))
    MIPS_RESUME_BEGIN MIPS_RESUME_CASE(1304) MIPS_RESUME_END
}

// Calls sub_1200, which never comes back here: nothing after the call may run.
MIPS_FUNC(sub_1400) {
    MIPS_ENTER(0x1400)
    set32(ctx.r[31], 0x1408u);                                     // 1400: jal 1200 ; nop
    MIPS_CALL(sub_1200, 0x1200, 0x1408)
loc_1408:
    set32(ctx.r[2], 5u);
    MIPS_RETURN(lo32(ctx.r[31]))
    MIPS_RESUME_BEGIN MIPS_RESUME_CASE(1408) MIPS_RESUME_END
}

// Goes on at the address in a1, wherever that is: a coroutine's switch.
MIPS_FUNC(sub_1500) {
    MIPS_ENTER(0x1500)
    MIPS_JUMP_INDIRECT(lo32(ctx.r[5]))                             // jr a1
    MIPS_RESUME_BEGIN MIPS_RESUME_END
}

// if (a0 == 0) return; --a0; goes on at sub_1600 (itself) by a jump: a loop that calls nothing.
MIPS_FUNC(sub_1600) {
    MIPS_ENTER(0x1600)
    if (lo32(ctx.r[4]) == 0u) MIPS_RETURN(lo32(ctx.r[31]))
    set32(ctx.r[4], lo32(ctx.r[4]) - 1u);
    set32(ctx.r[2], lo32(ctx.r[2]) + 1u);
    MIPS_TAIL_CALL(sub_1600, 0x1600)
    MIPS_RESUME_BEGIN MIPS_RESUME_END
}

static const CodeEntry<R3000Context> kEntries[] = {{0x000, 0x20, sub_1000}, {0x100, 0x0C, sub_1100}, {0x200, 0x0C, sub_1200}, {0x300, 0x20, sub_1300}, {0x400, 0x14, sub_1400}, {0x500, 0x08, sub_1500}, {0x600, 0x18, sub_1600}};
static const CodeSection<R3000Context> kSection = {".text", 0x1000, 0x618, 0, 0, kEntries, 7, true, nullptr, nullptr, 0};

// ---------------------------------------------------------------------------------------------------- the machine
class TestHost final : public Host<R3000Context> {
public:
    TestHost() { table.add(kSection, kSection.address); }
    FunctionTable<R3000Context> table{FlatMemory::code_mask};
    Clock clock;
    unsigned checkpoints = 0, calls_to_nowhere = 0;
    void run(R3000Context& ctx, uint8_t* base, uint32_t until) override { table.run(ctx, base, until); }
    void checkpoint(R3000Context& ctx, uint8_t*) override { (void)ctx; ++checkpoints; clock.service(); }
    void missing(R3000Context& ctx, uint8_t* base) override {
        if (table.enter(ctx, base)) return;                        // a label inside a function
        ++calls_to_nowhere;
        ctx.pc = lo32(ctx.r[31]);
    }
    void prepare(R3000Context& ctx) { table.attach(ctx); ctx.host = this; ctx.slice = &clock.slice(); set32(ctx.r[29], 0x8000); }
};

TEST_CASE(calls) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    CHECK_EQ((call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1000u, 20, 0x1100u)), 41);
    CHECK_EQ(lo32(ctx.r[29]), 0x8000u);
}

TEST_CASE(a_call_to_nowhere_asks_the_host) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1000u, 20, 0x5550u);
    CHECK_EQ(host.calls_to_nowhere, 1u);
}

TEST_CASE(left_without_returning) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    // sub_1000 calls sub_1400, which calls sub_1200, which goes to 0x1010, as longjmp does: sub_1400 is left where it was, and sub_1000 carries on at its label.
    CHECK_EQ((call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1000u, 0, 0x1400u, 0x1010u)), 101);
}

TEST_CASE(entered_in_the_middle) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    // Nobody is inside sub_1000: the table finds the function that contains 0x1010 and enters it there.
    set32(ctx.r[29], 0x7000);
    store_memory<FlatMemory, uint32_t>(memory.data(), 0x7000 + 20, kHostReturn);
    set32(ctx.r[2], 6);
    ctx.pc = 0x1010;
    host.run(ctx, memory.data(), kHostReturn);
    CHECK_EQ(lo32(ctx.r[2]), 7u);
    CHECK_EQ(lo32(ctx.r[29]), 0x7018u);
    CHECK(host.table.containing(0x1014) != nullptr);
    CHECK(host.table.containing(0x1080) == nullptr);
}

TEST_CASE(jumped_into_the_middle) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    // sub_1500 jumps to a label of sub_1000 through a pointer. The end of sub_1000 takes its return address from the stack.
    for (uint32_t at = 0x7F00; at < 0x8100; at += 4) store_memory<FlatMemory, uint32_t>(memory.data(), at, kHostReturn);
    set32(ctx.r[2], 6);
    CHECK_EQ((call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1500u, 0, 0x1010u)), 7);
    CHECK_EQ(host.calls_to_nowhere, 0u);
    // An address inside a function that is not a label: nobody can be entered there.
    call_guest<FlatEnv>(ctx, memory.data(), 0x1500u, 0, 0x1014u);
    CHECK_EQ(host.calls_to_nowhere, 1u);
}

TEST_CASE(jumps_do_not_pile_up) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    set32(ctx.r[2], 0);
    CHECK_EQ((call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1600u, 3000000)), 3000000);       // as host calls they would need some hundred megabytes of stack
}

TEST_CASE(attention) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1300u, 10);
    CHECK_EQ(host.checkpoints, 0u);                                // nothing is due
    const uint64_t before = host.clock.now();
    host.clock.attention();
    CHECK_EQ(host.clock.now(), before);
    call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1300u, 10);
    CHECK_EQ(host.checkpoints, 1u);
    CHECK_EQ(host.clock.now(), before + 50);
}

TEST_CASE(checkpoints_count_time) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    unsigned ticks = 0;
    Event tick([&](uint64_t when) { ++ticks; host.clock.at(tick, when + 100); });
    host.clock.at(tick, 100);
    CHECK_EQ((call_guest<FlatEnv, int32_t>(ctx, memory.data(), 0x1300u, 200)), 200);
    CHECK_EQ(host.clock.now(), uint64_t(1000));                    // 200 turns of 5 cycles
    CHECK(ticks == 9 || ticks == 10);
    CHECK(host.checkpoints >= 9);
    host.clock.cancel(tick);
}

static int64_t mixed(R3000Context& ctx, int32_t a, uint64_t b, const char* text, uint8_t last, bool flag) {
    return int64_t(a) + int64_t(b) + int64_t(text[0]) + last + int64_t(flag) + int64_t(lo32(ctx.r[16]));
}
static float half(float v) { return v / 2; }                       // no floating point registers on this processor: it travels in an integer one
static Jump away(R3000Context& ctx, uint32_t where) { ctx.pc = where; return {}; }

TEST_CASE(host_functions) {
    std::vector<uint8_t> memory(0x10000);
    TestHost host;
    R3000Context ctx;
    host.prepare(ctx);
    host.table.set(0x2000, &guest_function<FlatEnv, &mixed>);
    host.table.set(0x2004, &guest_function<FlatEnv, &half>);
    host.table.set(0x2008, &guest_function<FlatEnv, &away>);
    memory[0x3000] = 'A';
    set32(ctx.r[16], 1000);
    const int64_t r = call_guest<FlatEnv, int64_t>(ctx, memory.data(), 0x2000u, -5, uint64_t(1) << 32, 0x3000u, uint8_t(7), true);
    CHECK(r == (int64_t(1) << 32) - 5 + 65 + 7 + 1 + 1000);
    CHECK((call_guest<FlatEnv, float>(ctx, memory.data(), 0x2004u, 3.0f)) == 1.5f);
    call_guest<FlatEnv>(ctx, memory.data(), 0x2008u, kHostReturn);
}

TEST_CASE(code_that_moves) {
    static uint32_t placed = 0;
    static const CodeEntry<R3000Context> entries[] = {{0, 0x0C, sub_1100}};
    static const CodeSection<R3000Context> section = {"overlay", 0, 0x40, 7, 0, entries, 1, false, &placed, nullptr, 0};
    TestHost host;
    host.table.add(section, 0x4000);
    CHECK_EQ(placed, 0x4000u);
    CHECK(host.table.find(0x4000) == sub_1100);
    host.table.add(section, 0x4020);                               // it moved, over itself
    CHECK_EQ(placed, 0x4020u);
    CHECK(host.table.find(0x4000) == nullptr);
    CHECK(host.table.find(0x4020) == sub_1100);
    host.table.remove(0x4030, 4);                                  // data after its function
    CHECK(host.table.find(0x4020) == sub_1100);
    CHECK_EQ(host.table.placed().size(), size_t(2));
    host.table.remove(0x4000, 0x100);
    CHECK(host.table.find(0x4020) == nullptr);
    CHECK_EQ(host.table.placed().size(), size_t(1));               // the section of the other tests
    const uint8_t code[8] = {1, 2, 3, 4, 5, 6, 7, 8}, other[8] = {1, 2, 3, 4, 9, 9, 9, 9};
    const uint32_t relocated[1] = {4};
    CHECK(code_hash(code, 8) != code_hash(other, 8));
    CHECK(code_hash(code, 8, relocated, 1) == code_hash(other, 8, relocated, 1));
}

TEST_MAIN_BEGIN
RUN(calls);
RUN(a_call_to_nowhere_asks_the_host);
RUN(left_without_returning);
RUN(entered_in_the_middle);
RUN(jumped_into_the_middle);
RUN(jumps_do_not_pile_up);
RUN(attention);
RUN(checkpoints_count_time);
RUN(host_functions);
RUN(code_that_moves);
TEST_MAIN_END
