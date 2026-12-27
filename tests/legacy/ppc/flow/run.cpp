// Runs the branches of guest.hpp and compares them with the definition of BO and BI.
#include "guest.h"

#include "flow/machine.hpp"
#include "nue_test.h"

#include <thread>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
Machine* g_machine;
constexpr bool kWide = std::is_same_v<PPCContext, PPCContextCell>;             // CTR is compared with zero on 64 bits, and not on 32
int g_polls;
uint32_t g_entered;
const char* g_depth;

struct Outcome { bool taken; uint64_t ctr; };
Outcome branch(uint32_t bo, uint64_t ctr, uint32_t value) {
    if (!(bo & 4)) --ctr;
    const bool zero = kWide ? ctr == 0 : uint32_t(ctr) == 0;
    const bool counter = (bo & 4) || zero == bool(bo & 2), bit = (bo & 0x10) || (value > 1) == bool(bo & 8);
    return {counter && bit, ctr};
}
bool same_ctr(uint64_t a, uint64_t b) { return kWide ? a == b : uint32_t(a) == uint32_t(b); }

TEST_CASE(conditions) {
    Machine& m = *g_machine;
    const uint32_t answer = m.at("answer");
    for (const uint32_t bo : {0u, 2u, 4u, 8u, 10u, 12u, 16u, 18u, 20u}) {
        const std::string n = std::to_string(bo);
        for (const uint64_t ctr : {uint64_t(0), uint64_t(1), uint64_t(2), uint64_t(0x100000000), uint64_t(0x100000001)})
            for (const uint32_t value : {0u, 1u, 2u, 9u}) {
                const Outcome is = branch(bo, ctr, value);
                const uint32_t expected = is.taken ? 200 : 100;
                const int before = nue_test::failures();
                CHECK_EQ(m.run("bc_" + n, ctr, value), expected);
                CHECK(same_ctr(m.ctx.ctr.u64, is.ctr));
                CHECK_EQ(m.run("bclr_" + n, ctr, value), expected);
                CHECK(same_ctr(m.ctx.ctr.u64, is.ctr));
                CHECK_EQ(m.run("bcl_" + n, ctr, value), expected);
                CHECK(same_ctr(m.ctx.ctr.u64, is.ctr));
                CHECK_EQ(m.ctx.r5.u32, m.at("bcl_" + n) + 5 * 4);               // LR is written whether it goes or not
                CHECK_EQ(m.run("bclrl_" + n, ctr, value, answer), expected);
                CHECK(same_ctr(m.ctx.ctr.u64, is.ctr));
                CHECK_EQ(m.ctx.r5.u32, m.at("bclrl_" + n) + 6 * 4);
                if (bo & 4) {
                    CHECK_EQ(m.run("bcctr_" + n, 0, value, answer), expected);
                    CHECK_EQ(m.ctx.ctr.u32, answer);
                    CHECK_EQ(m.run("bcctrl_" + n, 0, value, answer), expected);
                    CHECK_EQ(m.ctx.r5.u32, m.at("bcctrl_" + n) + 5 * 4);
                }
                if (nue_test::failures() != before) std::printf("    BO %s, CTR %llx, value %u\n", n.c_str(), static_cast<unsigned long long>(ctr), value);
            }
    }
}
TEST_CASE(program_counter) {
    Machine& m = *g_machine;
    CHECK_EQ(m.run("pc"), m.at("pc") + 8);
    CHECK_EQ(m.run("pc_always"), m.at("pc_always") + 8);
    CHECK_EQ(m.run("tail_if_zero", 0), 200u);
    CHECK_EQ(m.run("tail_if_zero", 1), 100u);
}
TEST_CASE(helpers) {
    Machine& m = *g_machine;
    m.ctx.r14.u64 = 1014;
    m.ctx.r28.u64 = 1028;
    m.ctx.r29.u64 = 1029;
    m.ctx.r30.u64 = 1030;
    m.ctx.r31.u64 = 1031;
    CHECK_EQ(m.run("framed", 100, 20), 125u);
    CHECK_EQ(m.ctx.r1.u32, kStackTop - 0x100);
    CHECK(m.ctx.r14.u32 == 1014 && m.ctx.r28.u32 == 1028 && m.ctx.r29.u32 == 1029 && m.ctx.r30.u32 == 1030 && m.ctx.r31.u32 == 1031);
    const uint32_t old = kStackTop - 0x100;                                     // it was entered in the middle: r29 to r31 were saved and nothing below
    CHECK(from_be<uint32_t>(m.base + old - 4) == 1031 && from_be<uint32_t>(m.base + old - 12) == 1029 && from_be<uint32_t>(m.base + old - 16) == 0);
    CHECK(m.table.find(0x80003100 + 15 * 4) != m.table.miss() && m.table.find(0x80003158 + 17 * 4) != m.table.miss());
}
TEST_CASE(tables) {
    Machine& m = *g_machine;
    CHECK_EQ(m.run("choose", 0), 11u);
    CHECK_EQ(m.run("choose", 1), 22u);
    CHECK_EQ(m.run("choose", 2), 200u);                                         // a label that is another function
    CHECK_EQ(m.run("choose_address", 0x80003248), 11u);
    CHECK_EQ(m.run("choose_address", 0x80003250), 22u);
    int misses = 0;
    try { m.run("choose", 3); } catch (const Stopped& s) { misses += s.why == PPCStop::SwitchMiss && s.address == 0x80003204; }
    try { m.run("choose_address", 0x8000324C); } catch (const Stopped& s) { misses += s.why == PPCStop::SwitchMiss && s.address == 0x80003244; }
    CHECK_EQ(misses, 2);
}
// The host's stack is as deep after 100,000 jumps from function to function as after one.
TEST_CASE(tail_calls) {
    Machine& m = *g_machine;
    m.host(0xC0000008, [](PPCContext& c, uint8_t*) { g_depth = static_cast<const char*>(__builtin_frame_address(0)); c.r3.u64 = c.r4.u64; });
    for (const char* name : {"hop_a", "hop_c"}) {
        CHECK_EQ(m.run(name, 1, 0, m.at(name)), 1u);
        const char* const shallow = g_depth;
        CHECK_EQ(m.run(name, 100000, 0, m.at(name)), 100000u);
        const ptrdiff_t grown = shallow - g_depth;
        CHECK(grown < 4096 && grown > -4096);
        std::printf("  %s: %lld bytes\n", name, static_cast<long long>(grown));
    }
}
TEST_CASE(hooks) {
    Machine& m = *g_machine;
    m.hooks.poll = [](PPCContext& c, uint8_t*) { ++g_polls; c.downcount = 10; };
    m.hooks.enter = [](PPCContext& c, uint8_t*, uint32_t function) { g_entered = function; c.attention = 0; };
    m.ctx.downcount = 10;
    g_polls = 0;
    m.run("count_down", 100);
    CHECK_EQ(g_polls, 9);                                                       // 99 times back
    m.ctx.downcount = 10;
    g_polls = 0;
    m.run("hop_a", 1000, 0, 0);
    CHECK(g_polls >= 49);                                                       // a loop of two functions, with one jump back in each round
    m.ctx.attention = 1;
    m.run("tail_if_zero", 0);
    CHECK_EQ(g_entered, m.at("tail_if_zero"));
    CHECK_EQ(m.ctx.attention, 0u);
}
// A guest that waits for a word another thread writes: it sees the word, and what was written before it (ordered_memory).
TEST_CASE(other_thread) {
    Machine& m = *g_machine;
    m.hooks.poll = [](PPCContext& c, uint8_t*) { c.downcount = 100; std::this_thread::yield(); };
    m.ctx.downcount = 100;
    constexpr uint32_t kRounds = 3000, kFlag = 0x80010000, kData = 0x80010080;
    auto* const flag = reinterpret_cast<uint32_t*>(m.base + kFlag);
    auto* const data = reinterpret_cast<uint32_t*>(m.base + kData);
    std::thread writer([=] {
        for (uint32_t k = 1; k <= kRounds; ++k) {
            __atomic_store_n(data, __builtin_bswap32(k), __ATOMIC_RELAXED);
            __atomic_store_n(flag, __builtin_bswap32(1), __ATOMIC_RELEASE);
            while (__atomic_load_n(flag, __ATOMIC_ACQUIRE) != 0) std::this_thread::yield();
        }
    });
    CHECK_EQ(m.run("serve", kFlag, kData, kRounds), kRounds * (kRounds + 1) / 2);
    writer.join();
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Machine machine;
    g_machine = &machine;
    CHECK(machine.open(std::filesystem::path(argv[1]) / "program", guest_module));
    if (nue_test::failures()) return 1;
    RUN(conditions);
    RUN(program_counter);
    RUN(helpers);
    RUN(tables);
    RUN(tail_calls);
    RUN(hooks);
    RUN(other_thread);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
