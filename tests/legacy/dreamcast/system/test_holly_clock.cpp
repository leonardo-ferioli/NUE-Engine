// The clock beside the sound chip. Dates are counted here with the calendar of the C library, which is another way to get there than the module's.
#include "holly_support.hpp"

#include "nue_legacy/dreamcast/system/holly_clock.hpp"

#include <ctime>

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using system::SoundChipClock;

namespace {

constexpr uint32_t kHigh = 0x00710000, kLow = 0x00710004, kLock = 0x00710008;
uint32_t halves(SoundChipClock& clock) { return uint32_t(clock.read(kHigh, 4)) << 16 | uint32_t(clock.read(kLow, 4)); }

}  // namespace

TEST_CASE(guest_time_moves_it) {
    TestBus bus;
    bus.advance(12345);
    SoundChipClock clock(bus, 0x7FFFFFFE);
    CHECK_EQ(halves(clock), 0x7FFFFFFEu);
    bus.advance(kClock - 1);
    CHECK_EQ(halves(clock), 0x7FFFFFFEu);
    bus.advance(1);
    CHECK_EQ(halves(clock), 0x7FFFFFFFu);
    CHECK_EQ(clock.read(kHigh, 2), uint64_t(0x7FFF));
    CHECK_EQ(clock.read(kLow, 2), uint64_t(0xFFFF));
    bus.advance(kClock);
    CHECK_EQ(halves(clock), 0x80000000u);                          // both halves change
    bus.advance(kClock * 86400);
    CHECK_EQ(halves(clock), 0x80000000u + 86400);
    CHECK_EQ(clock.read(kLock, 4), uint64_t(0));
}

TEST_CASE(the_lock) {
    TestBus bus;
    LogOfHolly log;
    SoundChipClock clock(bus, 1000);
    CHECK(clock.locked());
    clock.write(kLow, 0x1234, 4);
    clock.write(kHigh, 0x5678, 4);
    CHECK_EQ(halves(clock), 1000u);
    CHECK_EQ(log.with("locked"), 1u);
    clock.write(kLock, 1, 4);
    CHECK(!clock.locked());
    clock.write(kLow, 0xABCD1234, 4);                              // only 16 bits count
    CHECK(!clock.locked());
    clock.write(kHigh, 0x5678, 4);
    CHECK_EQ(halves(clock), 0x56781234u);
    CHECK(clock.locked());                                         // the high half closes it
    clock.write(kLow, 0, 4);
    clock.write(kHigh, 0, 4);
    CHECK_EQ(halves(clock), 0x56781234u);
    clock.write(kLock, 1, 4);
    clock.write(kLock, 0, 4);
    clock.write(kLow, 0, 4);
    CHECK_EQ(halves(clock), 0x56781234u);
}

// The low half begins a new second. The high one does not: the second that runs goes on.
TEST_CASE(the_part_of_a_second) {
    TestBus bus;
    SoundChipClock clock(bus, 1000);
    bus.advance(kClock / 4 * 3);
    clock.write(kLock, 1, 4);
    clock.write(kLow, 2000, 4);
    bus.advance(kClock / 2);
    CHECK_EQ(halves(clock), 2000u);
    clock.write(kHigh, 1, 4);
    CHECK_EQ(halves(clock), 0x10000u + 2000);
    bus.advance(kClock / 2 - 1);
    CHECK_EQ(halves(clock), 0x10000u + 2000);
    bus.advance(1);
    CHECK_EQ(halves(clock), 0x10000u + 2001);
}

// Libraries set it like this, and read it back to see whether it took.
TEST_CASE(set_by_a_library) {
    TestBus bus;
    SoundChipClock clock(bus, 5);
    const uint32_t wanted = 978307200u + SoundChipClock::kFrom1950To1970;                                         // the first of January 2001
    clock.write(kLock, 1, 4);
    clock.write(kLow, wanted & 0xFFFF, 4);
    clock.write(kHigh, wanted >> 16, 4);
    CHECK_EQ(halves(clock) - SoundChipClock::kFrom1950To1970, 978307200u);
    clock.write(kLock, 0, 4);
    clock.set(77);                                                 // and the host, whenever it likes
    CHECK_EQ(clock.seconds(), 77u);
}

// The host's own time: what the C library makes of the clock's local date must be the moment that it was.
TEST_CASE(the_time_of_the_host) {
    std::time_t before = 0, after = 0;
    uint32_t shown = 0;
    before = std::time(nullptr);
    shown = SoundChipClock::host_time();
    after = std::time(nullptr);
    std::tm date{};
    date.tm_year = 70;                                             // 1970-01-01, and the clock's seconds as so many days and seconds after it
    const uint32_t since = shown - SoundChipClock::kFrom1950To1970;
    date.tm_mday = 1 + int(since / 86400);
    date.tm_sec = int(since % 86400 % 60);
    date.tm_min = int(since % 86400 / 60 % 60);
    date.tm_hour = int(since % 86400 / 3600);
    date.tm_isdst = -1;
    const std::time_t back = std::mktime(&date);
    CHECK(back != std::time_t(-1));
    const auto near_to = [&](std::time_t t) { return t >= before && t <= after; };
    CHECK(near_to(back) || near_to(back - 3600) || near_to(back + 3600));                       // in the hour that comes twice when summer time ends, the date alone does not say which one it is
    TestBus bus;
    SoundChipClock clock(bus);
    CHECK(clock.seconds() - shown <= 5);
}

TEST_MAIN_BEGIN
RUN(guest_time_moves_it);
RUN(the_lock);
RUN(the_part_of_a_second);
RUN(set_by_a_library);
RUN(the_time_of_the_host);
TEST_MAIN_END
