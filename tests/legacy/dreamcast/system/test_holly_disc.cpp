// From the disc drive into memory. The drive is written here: it has the bytes that the test gave it, and says so by raising its line. One cycle for each byte.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {

constexpr uint32_t kTo = 0x7404, kBytes = 0x7408, kDirection = 0x740C, kOn = 0x7414, kStart = 0x7418, kWindow = 0x74B8, kReached = 0x74F4, kMoved = 0x74F8;

class Drive final : public GdData {
public:
    uint32_t ready = 0, given = 0;                                 // bytes that it has, and that it gave since the beginning
    uint32_t dma_read(uint8_t* out, uint32_t bytes) override {
        const uint32_t count = std::min(bytes, ready);
        for (uint32_t i = 0; i < count; ++i) out[i] = pattern(given + i);
        ready -= count;
        given += count;
        return count;
    }
};

struct Setup : Rig {
    Setup() { holly.set_gd(&drive); }
    Drive drive;

    void start(uint32_t to, uint32_t bytes) {
        set(kTo, to);
        set(kBytes, bytes);
        set(kDirection, 1);
        set(kOn, 1);
        set(kStart, 1);
    }
    // The drive has read more: its line goes down while the program looks at it, and comes up again.
    void more(uint32_t bytes) {
        drive.ready += bytes;
        bus.lower(kGdRom);
        bus.raise(kGdRom);
    }
};

}  // namespace

TEST_CASE(sectors) {
    Setup c;
    c.drive.ready = 0x100000;
    c.start(0x0C010000, 16 * 2048);
    CHECK_EQ(c.get(kStart), 1u);
    CHECK_EQ(c.get(kReached), 0x0C010000u);
    CHECK_EQ(c.get(kMoved), 0u);
    c.bus.advance(5000);
    CHECK_EQ(c.get(kMoved), 4992u);
    CHECK_EQ(c.get(kReached), 0x0C010000u + 4992);
    CHECK(c.memory(0x0C010000, 4992) == given_from(0, 4992));
    CHECK_EQ(c.word(0x0C010000 + 4992), 0u);                       // what has not moved is not there
    c.bus.advance(16 * 2048 - 5001);
    CHECK_EQ(c.count(kGdDmaDone), 0u);
    CHECK(c.bus.code_writes.empty());
    c.bus.advance(1);
    CHECK_EQ(c.count(kGdDmaDone), 1u);
    CHECK_EQ(c.get(0x6900), 1u << 14);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kOn), 1u);
    CHECK_EQ(c.get(kMoved), 0x8000u);
    CHECK_EQ(c.get(kReached), 0x0C018000u);
    CHECK_EQ(c.drive.given, 0x8000u);                              // and no more than was asked for
    CHECK(c.memory(0x0C010000, 0x8000) == given_from(0, 0x8000));
    CHECK_EQ(c.bus.code_writes.size(), size_t(1));                 // a program may have arrived: told once, for all of it
    CHECK((c.bus.code_writes[0] == std::pair<uint32_t, uint32_t>(0x0C010000, 0x8000)));
}

// The drive has a third of it, then another, then the rest.
TEST_CASE(in_three_pieces) {
    Setup c;
    c.drive.ready = 2048;
    c.start(0x0C010000, 3 * 2048);
    c.bus.advance(100000);
    CHECK_EQ(c.get(kMoved), 2048u);
    CHECK_EQ(c.get(kStart), 1u);
    CHECK_EQ(c.count(kGdDmaDone), 0u);
    c.more(2048);
    c.bus.advance(1000);
    CHECK_EQ(c.get(kMoved), 2048u + 992);
    c.bus.advance(100000);
    CHECK_EQ(c.get(kMoved), 4096u);
    CHECK_EQ(c.get(kReached), 0x0C011000u);
    CHECK_EQ(c.count(kGdDmaDone), 0u);
    c.more(2048);
    CHECK_EQ(c.until(kGdDmaDone, 100000), uint64_t(2048));
    CHECK_EQ(c.count(kGdDmaDone), 1u);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK(c.memory(0x0C010000, 3 * 2048) == given_from(0, 3 * 2048));
    CHECK((c.bus.code_writes == std::vector<std::pair<uint32_t, uint32_t>>{{0x0C010000, 3 * 2048}}));
}

// Nothing is ready when it starts; and a word from the drive when no transfer waits is only an interrupt.
TEST_CASE(the_drive_is_late) {
    Setup c;
    c.more(0);
    c.start(0x0C010000, 2048);
    c.bus.advance(1000000);
    CHECK_EQ(c.get(kMoved), 0u);
    c.more(4096);
    c.more(0);
    CHECK_EQ(c.until(kGdDmaDone, 100000), uint64_t(2048));
    CHECK_EQ(c.drive.given, 2048u);
    c.start(0x0C020000, 2048);                                     // the next one gets what the drive has left
    CHECK_EQ(c.until(kGdDmaDone, 100000), uint64_t(2048));
    CHECK(c.memory(0x0C020000, 2048) == given_from(2048, 2048));
}

TEST_CASE(switched_off) {
    Setup c;
    c.drive.ready = 0x10000;
    c.start(0x0C010000, 0x10000);
    c.bus.advance(20000);
    c.set(kOn, 0);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kMoved), 20000u);
    c.bus.advance(1000000);
    CHECK_EQ(c.count(kGdDmaDone), 0u);
    CHECK_EQ(c.drive.given, 20000u);
    CHECK((c.bus.code_writes == std::vector<std::pair<uint32_t, uint32_t>>{{0x0C010000, 20000}}));
}

TEST_CASE(refused) {
    Setup c;
    LogOfHolly log;
    c.drive.ready = 0x10000;
    c.set(kTo, 0x0C010000);
    c.set(kBytes, 2048);
    c.set(kDirection, 1);
    c.set(kStart, 1);                                              // not switched on
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(log.with("SB_GDEN"), 1u);
    c.set(kOn, 1);
    c.set(kDirection, 0);
    c.set(kStart, 1);                                              // to the drive
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(log.with("SB_GDDIR"), 1u);
    c.holly.set_gd(nullptr);
    c.set(kDirection, 1);
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(log.with("set_gd"), 1u);
    c.bus.advance(100000);
    CHECK_EQ(c.count(kGdDmaDone), 0u);
    CHECK_EQ(c.drive.given, 0u);
}

TEST_CASE(outside_of_the_window) {
    Setup c;
    c.drive.ready = 0x100000;
    c.set(kWindow, 0x88434047);                                    // 0x0C000000 to 0x0C7FFFFF
    c.start(0x0C800000, 2048);
    c.bus.advance(100000);
    CHECK_EQ(c.get(0x6908), 1u << 12);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.drive.given, 0u);
    c.set(0x6908, 0xFFFFFFFF);
    c.start(0x0C7FFC00, 2048);                                     // half of it has room
    c.bus.advance(100000);
    CHECK_EQ(c.get(0x6908), 1u << 13);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kMoved), 1024u);
    CHECK_EQ(c.drive.given, 1024u);
    CHECK_EQ(c.word(0x0C800000), 0u);
    CHECK_EQ(c.count(kGdDmaDone), 0u);
    // A console that was just switched on allows nothing, until its boot ROM or the program does.
    system::HollySettings s = one_cycle_a_byte();
    s.open_memory = 0x7F00;
    Rig cold(s);
    Drive drive;
    drive.ready = 2048;
    cold.holly.set_gd(&drive);
    cold.set(kTo, 0x0C010000);
    cold.set(kBytes, 2048);
    cold.set(kDirection, 1);
    cold.set(kOn, 1);
    cold.set(kStart, 1);
    CHECK_EQ(cold.get(0x6908), 1u << 12);
    cold.set(kWindow, 0x8843007F);
    cold.set(kOn, 1);
    cold.set(kStart, 1);
    cold.bus.advance(2048);
    CHECK_EQ(cold.count(kGdDmaDone), 1u);
}

// Lengths that are no multiple of 32, and a transfer across the end of memory, which repeats.
TEST_CASE(odd_ends) {
    Setup c;
    c.drive.ready = 0x10000;
    c.start(0x0C010000, 100);
    CHECK_EQ(c.until(kGdDmaDone, 1000), uint64_t(100));
    CHECK(c.memory(0x0C010000, 100) == given_from(0, 100));
    CHECK_EQ(c.word(0x0C010064), 0u);
    c.start(0x0CFFF000, 0x2000);
    CHECK_EQ(c.until(kGdDmaDone, 100000), uint64_t(0x2000));
    CHECK(c.memory(0x0CFFF000, 0x2000) == given_from(100, 0x2000));
    CHECK(c.memory(kMemory, 0x1000) == given_from(100 + 0x1000, 0x1000));
}

TEST_MAIN_BEGIN
RUN(sectors);
RUN(in_three_pieces);
RUN(the_drive_is_late);
RUN(switched_off);
RUN(refused);
RUN(outside_of_the_window);
RUN(odd_ends);
TEST_MAIN_END
