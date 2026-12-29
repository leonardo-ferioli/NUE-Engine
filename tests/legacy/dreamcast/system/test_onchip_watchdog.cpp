// The watchdog. Its periods are the ones that KallistiOS measured: 256 counts of 32 processor cycles are 41 microseconds, and each clock has half the pace of the one before.
#include "onchip_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {
constexpr uint32_t kCount = 0x5A00, kControl = 0xA500;             // the patterns that open the two registers
constexpr uint32_t kOn = 0x80, kResets = 0x40, kManual = 0x20, kReset = 0x10, kThrough = 0x08;
}  // namespace

TEST_CASE(an_interval_timer) {
    for (uint32_t clock = 0; clock < 8; ++clock) {
        Rig c;
        const uint64_t each = uint64_t(32) << clock;
        c.set16(IPRB, 0xE000);
        c.set16(WTCNT, kCount | 250);
        c.set16(WTCSR, kControl | kOn | clock);
        CHECK_EQ(c.get8(WTCNT), 250u);
        c.spend(each * 5 + each - 1);
        CHECK_EQ(c.get8(WTCNT), 255u);
        CHECK_EQ(c.get8(WTCSR), kOn | clock);
        CHECK_EQ(c.next(), each * 6);
        c.advance(1);
        CHECK_EQ(c.get8(WTCNT), 0u);
        CHECK_EQ(c.get8(WTCSR), kOn | kThrough | clock);
        CHECK_EQ(c.pending().level, 14u);
        CHECK_EQ(c.pending().code, 0x560u);
        CHECK_EQ(c.pending().source, unsigned(kWatchdog));
        CHECK(c.nothing_armed());                                  // until the flag is cleared
        c.set16(WTCSR, kControl | kOn | kThrough | clock);         // a 1 leaves it
        CHECK_EQ(c.pending().level, 14u);
        c.set16(WTCSR, kControl | kOn | clock);
        CHECK_EQ(c.pending().level, 0u);
        CHECK_EQ(c.next(), each * (6 + 256));
        c.advance(each * 256);
        CHECK_EQ(c.bus.count(kWatchdog), 2u);
    }
}

TEST_CASE(written_only_with_the_pattern) {
    LogOfChip log;
    Rig c;
    c.set16(WTCNT, 7);
    c.set16(WTCNT, kControl | 7);
    c.set8(WTCNT, 7);
    c.set16(WTCSR, kCount | kOn);
    c.set8(WTCSR, kOn);
    CHECK_EQ(c.get8(WTCNT), 0u);
    CHECK_EQ(c.get8(WTCSR), 0u);
    CHECK_EQ(log.with("WTCNT"), 1u);
    CHECK_EQ(log.with("WTCSR"), 1u);
    CHECK(c.nothing_armed());
}

TEST_CASE(stopped_it_keeps_its_count) {
    Rig c;
    c.set16(WTCSR, kControl | kOn);
    c.spend(32 * 100);
    c.set16(WTCSR, kControl);
    c.spend(32 * 1000);
    CHECK_EQ(c.get8(WTCNT), 100u);
    c.set16(WTCSR, kControl | kOn | 1);
    c.spend(64 * 10);
    CHECK_EQ(c.get8(WTCNT), 110u);
}

TEST_CASE(a_program_that_feeds_it) {
    Rig c;
    std::vector<bool> resets;
    c.chip.on_watchdog_reset([&](bool manual) { resets.push_back(manual); });
    c.set16(WTCSR, kControl | kOn | kResets | kManual);
    for (unsigned i = 0; i < 20; ++i) {
        c.advance(32 * 200);
        c.set16(WTCNT, kCount);
    }
    CHECK(resets.empty());
    c.advance(32 * 256 - 1);
    CHECK(resets.empty());
    c.advance(1);                                                  // it has forgotten to
    CHECK(resets == std::vector<bool>(1, true));
    CHECK_EQ(c.get8(WTCSR), kOn | kResets | kManual | kReset);
    CHECK(!c.up(kWatchdog));
    c.set16(WTCSR, kControl | kOn | kResets);
    c.advance(32 * 256);
    CHECK_EQ(resets.size(), size_t(2));
    CHECK(!resets.back());
}

TEST_CASE(nobody_resets_the_console) {
    LogOfChip log;
    Rig c;
    c.set16(WTCSR, kControl | kOn | kResets);
    c.advance(32 * 256 * 3);
    CHECK_EQ(log.with("the watchdog ran out"), 1u);
}

TEST_MAIN_BEGIN
    RUN(an_interval_timer);
    RUN(written_only_with_the_pattern);
    RUN(stopped_it_keeps_its_count);
    RUN(a_program_that_feeds_it);
    RUN(nobody_resets_the_console);
TEST_MAIN_END
