// Every case of make_guest.cpp, recompiled and interpreted: the same registers, the same local store, and the same questions to the host at the same places with the same registers.
#include "first/both_ways.hpp"
#include "flow/cases.hpp"
#include "guest.h"

#include <chrono>
#include <thread>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
std::vector<uint8_t> program;

// Every register that the program did not set has something in it: one that the recompiled code forgets to load or to give back is seen.
void prepare(Side& side, uint32_t which) {
    uint32_t v = 0x9E3779B9u * (which + 1);
    for (uint32_t r = 0; r < 128; ++r) {
        if (r == 1) continue;
        for (uint32_t n = 0; n < 4; ++n) v ^= v << 13, v ^= v >> 17, v ^= v << 5, spu_set_word(side.ctx.r[r], n, v);
    }
    spu_preferred(side.ctx.r[3], which);
    side.console.go_on_below = kGoesOnBelow;
    side.console.answer = [n = 0u](SPUContext&, uint32_t channel) mutable { return ++n * 0x01010101u * channel; };
    side.console.take = [&side](SPUContext&, uint32_t channel, uint32_t) { if (channel == MfcCmd) side.console.waiting = true; };
}
// To the end of the case. The stops before it leave run(), and it is called again.
void go(Side& side) {
    for (int n = 0; n < 100; ++n) if (side.go() != kStopped || side.console.asked.back().number == kEnd) return;
}

TEST_CASE(each_way_of_going) {
    for (uint32_t which = 0; which < kCases; ++which) {
        auto a = std::make_unique<Side>(true, program), b = std::make_unique<Side>(false, program);
        for (Side* side : {a.get(), b.get()}) prepare(*side, which), go(*side);
        CHECK(same(*a, *b, kCaseNames[which]));
        CHECK_EQ(a->ctx.leave, uint32_t(which == kHalts ? kHalted : kStopped));
        if (which != kHalts) CHECK_EQ(a->console.asked.back().number, kEnd);
        if (missed_sum()) std::printf("  %s\n", kCaseNames[which]);
        CHECK_EQ(missed_sum(), 0ull);
    }
    say_missed();
}

// That both are right, and not only the same.
TEST_CASE(results) {
    const auto end_of = [](uint32_t which) {
        auto side = std::make_unique<Side>(true, program);
        prepare(*side, which), go(*side);
        return side;
    };
    CHECK_EQ(end_of(kRecursion)->word(10), 144u);
    CHECK_EQ(end_of(kIndirect)->word(10), ((1u + 40) * 3 + 488) * 3);
    CHECK_EQ(end_of(kAbsoluteTable)->word(10), (((((1u * 8 + 2) * 8 + 3) * 8 + 4) * 8 + 5) * 8) + 5);
    CHECK_EQ(end_of(kRelativeTable)->word(10), ((1u * 8 + 2) * 8 + 3) * 8 + 4);
    CHECK_EQ(end_of(kAbsolute)->word(10), 145u);
    CHECK_EQ(end_of(kHalts)->word(10), 6u);
    CHECK_EQ(end_of(kSync)->word(10), 42u);
    CHECK_EQ(end_of(kDeep)->word(11), 600000u);
    CHECK_EQ(end_of(kDeepPair)->word(11), 100000u);
    const auto interrupts = end_of(kInterrupts);
    CHECK_EQ(interrupts->word(71), 5u);                 // times that the handler ran
    CHECK_EQ(interrupts->word(73), 1u);
    CHECK_EQ(interrupts->word(74), 0u);
    CHECK_EQ(interrupts->word(75), 102u);
    CHECK_EQ(end_of(kEventCall)->word(11), 32u);        // called once
    CHECK_EQ(end_of(kChannels)->word(13), end_of(kChannels)->word(10) & kCodeMask);
}

// Loops that only another thread can end: by a word that they look at, and by the end of the program.
TEST_CASE(other_threads) {
    for (const uint32_t which : {uint32_t(kPoll), uint32_t(kEndless), uint32_t(kStandsStill)}) {
        for (const bool translated : {true, false}) {
            const auto side = std::make_unique<Side>(translated, program);
            prepare(*side, which);
            bool runs = false;
            side->console.take = [&](SPUContext&, uint32_t, uint32_t) { __atomic_store_n(&runs, true, __ATOMIC_RELEASE); };
            std::thread spu([&] { side->go(); });
            while (!__atomic_load_n(&runs, __ATOMIC_ACQUIRE)) std::this_thread::yield();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if (which == kPoll) __atomic_store_n(reinterpret_cast<uint32_t*>(side->ls + kFlag), 0x01000000u, __ATOMIC_RELEASE);
            else __atomic_store_n(&side->ctx.leave, uint32_t(kEnded), __ATOMIC_RELEASE);
            spu.join();
            CHECK_EQ(side->ctx.leave, uint32_t(which == kPoll ? kStopped : kEnded));
            if (which == kPoll) CHECK_EQ(side->word(4), 1u);
        }
    }
    CHECK_EQ(missed_sum(), 0ull);
    say_missed();
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    program = read_file(std::string(argv[1]) + "/guest.elf");
    add_image(guest_image);
    RUN(each_way_of_going);
    RUN(results);
    RUN(other_threads);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
