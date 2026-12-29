// The four channels of the G2 bus: sound memory first, then the expansion port. A recorder is the device at the other end; it gives the bytes that its addresses say.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {

// Of the first channel; 0x20 further for each of the others, and 0x10 for the ones that count.
constexpr uint32_t kDevice = 0x7800, kHere = 0x7804, kBytes = 0x7808, kDirection = 0x780C, kTrigger = 0x7810, kOn = 0x7814, kStart = 0x7818, kSuspend = 0x781C;
constexpr uint32_t kDeviceReached = 0x78C0, kHereReached = 0x78C4, kLeft = 0x78C8, kWindow = 0x78BC;
constexpr uint32_t kOnce = 0x80000000u;                            // with the length: the channel switches itself off at the end
constexpr uint32_t kSound = 0x00800000;

struct Setup : Rig {
    explicit Setup(const system::HollySettings& settings = one_cycle_a_byte()) : Rig(settings), sound(bus), port(bus) {
        bus.devices.add(kSound, 0x00800000, sound, "sound memory");
        bus.devices.add(0x01000000, 0x01000000, port, "expansion port");
        bus.devices.add(0x14000000, 0x04000000, port, "expansion port");
    }
    Recorder sound, port;

    void prepare(uint32_t device, uint32_t here, uint32_t bytes, bool to_memory = false, unsigned channel = 0) {
        const uint32_t at = channel * 0x20;
        set(kDevice + at, device);
        set(kHere + at, here);
        set(kBytes + at, bytes);
        set(kDirection + at, to_memory);
        set(kOn + at, 1);
    }
};

}  // namespace

TEST_CASE(to_sound_memory) {
    Setup c;
    c.fill(0x0C030000, 0x6000);
    c.prepare(kSound + 0x1000, 0x0C030000, kOnce | 0x6000);
    c.set(kTrigger, 5);                                            // as libraries set it: by the program, with a pin of the chip, and it may be suspended
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 1u);
    c.bus.advance(1000);
    CHECK_EQ(c.get(kLeft), 0x6000u - 992);
    CHECK_EQ(c.get(kHereReached), 0x0C030000u + 992);
    CHECK_EQ(c.get(kDeviceReached), kSound + 0x1000 + 992);
    CHECK_EQ(c.get(kBytes), kOnce | 0x6000u);                      // these stay until the end
    c.bus.advance(0x6000 - 1001);
    CHECK_EQ(c.count(kAicaDmaDone), 0u);
    c.bus.advance(1);
    CHECK_EQ(c.count(kAicaDmaDone), 1u);
    CHECK_EQ(c.get(0x6900), 1u << 15);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kOn), 0u);
    CHECK_EQ(c.get(kLeft), 0u);
    CHECK_EQ(c.get(kBytes), 0u);
    CHECK_EQ(c.get(kDevice), kSound + 0x7000);
    CHECK_EQ(c.get(kHere), 0x0C036000u);
    CHECK(c.sound.in_a_row(kSound + 0x1000));
    CHECK(c.sound.all() == c.memory(0x0C030000, 0x6000));
    CHECK(c.bus.code_writes.empty());
}

// Without the bit in the length the channel stays on, and goes on behind the first piece with a new length.
TEST_CASE(piece_after_piece) {
    Setup c;
    c.fill(0x0C030000, 0x300);
    c.prepare(kSound, 0x0C030000, 0x100);
    c.set(kStart, 1);
    c.bus.advance(0x100);
    CHECK_EQ(c.get(kOn), 1u);
    c.set(kBytes, kOnce | 0x200);
    c.set(kStart, 1);
    c.bus.advance(0x200);
    CHECK_EQ(c.count(kAicaDmaDone), 2u);
    CHECK_EQ(c.get(kOn), 0u);
    CHECK(c.sound.in_a_row(kSound));
    CHECK(c.sound.all() == c.memory(0x0C030000, 0x300));
}

TEST_CASE(to_main_memory) {
    Setup c;
    c.prepare(0x01840000, 0x0C040000, kOnce | 0x5000, true, 1);
    c.set(kStart + 0x20, 1);
    CHECK_EQ(c.until(kExt1DmaDone, 100000), uint64_t(0x5000));
    CHECK(c.memory(0x0C040000, 0x5000) == given_from(0x01840000, 0x5000));
    CHECK_EQ(c.word(0x0C045000), 0u);
    CHECK((c.bus.code_writes == std::vector<std::pair<uint32_t, uint32_t>>{{0x0C040000, 0x5000}}));
    CHECK(c.port.blocks.empty());
}

// Each has its own rate, registers and line, and they run side by side.
TEST_CASE(all_four) {
    system::HollySettings s;
    s.rates.sound = 100000000;                                     // two cycles a byte
    s.rates.expansion = 200000000;
    Setup c(s);
    c.fill(0x0C050000, 0x4000);
    for (uint32_t i = 0; i < 4; ++i) c.prepare(i ? 0x14000000 + i * 0x10000 : kSound, 0x0C050000 + i * 0x1000, kOnce | (0x400 + i * 0x100), false, i);
    for (uint32_t i = 0; i < 4; ++i) c.set(kStart + i * 0x20, 1);
    c.bus.advance(0x500 - 1);
    CHECK(c.bus.raised.empty());
    c.bus.advance(1);
    CHECK((c.bus.raised == std::vector<unsigned>{kExt1DmaDone}));
    CHECK_EQ(c.get(kLeft + 0x30), 0x700u - 0x500);
    c.bus.advance(0x300);
    CHECK((c.bus.raised == std::vector<unsigned>{kExt1DmaDone, kExt2DmaDone, kDevDmaDone, kAicaDmaDone}));
    CHECK(c.sound.all() == c.memory(0x0C050000, 0x400));
    std::vector<uint8_t> second, third, fourth;
    for (const Recorder::Block& b : c.port.blocks) {
        std::vector<uint8_t>& to = b.address < 0x14020000 ? second : b.address < 0x14030000 ? third : fourth;
        to.insert(to.end(), b.bytes.begin(), b.bytes.end());
    }
    CHECK(second == c.memory(0x0C051000, 0x500));
    CHECK(third == c.memory(0x0C052000, 0x600));
    CHECK(fourth == c.memory(0x0C053000, 0x700));
}

TEST_CASE(suspended) {
    Setup c;
    c.fill(0x0C030000, 0x4000);
    c.prepare(kSound, 0x0C030000, kOnce | 0x4000);
    c.set(kTrigger, 4);
    CHECK_EQ(c.get(kSuspend), 0x30u);                              // nothing runs
    c.set(kStart, 1);
    CHECK_EQ(c.get(kSuspend), 0x20u);
    c.bus.advance(0x1000);
    c.set(kSuspend, 1);
    CHECK_EQ(c.get(kSuspend), 0x30u);
    CHECK_EQ(c.get(kStart), 1u);
    const size_t there = c.sound.all().size();
    CHECK_EQ(there, size_t(0x1000));
    c.bus.advance(0x100000);
    CHECK_EQ(c.sound.all().size(), there);
    CHECK_EQ(c.get(kLeft), 0x3000u);
    CHECK_EQ(c.count(kAicaDmaDone), 0u);
    c.set(kSuspend, 0);
    CHECK_EQ(c.get(kSuspend), 0x20u);
    CHECK_EQ(c.until(kAicaDmaDone, 0x10000), uint64_t(0x3000));
    CHECK(c.sound.in_a_row(kSound));
    CHECK(c.sound.all() == c.memory(0x0C030000, 0x4000));

    c.set(kSuspend, 1);                                            // first the word, then the start: it does not get going
    c.prepare(kSound, 0x0C030000, kOnce | 0x100);
    c.set(kStart, 1);
    c.bus.advance(0x1000);
    CHECK_EQ(c.count(kAicaDmaDone), 1u);
    c.set(kSuspend, 0);
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kAicaDmaDone), 2u);

    c.set(kTrigger, 0);                                            // not allowed: the word changes nothing
    c.prepare(kSound, 0x0C030000, kOnce | 0x100);
    c.set(kStart, 1);
    c.set(kSuspend, 1);
    CHECK_EQ(c.get(kSuspend), 0x20u);
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kAicaDmaDone), 3u);
}

TEST_CASE(started_by_an_event) {
    Setup c;
    c.fill(0x0C030000, 0x200);
    c.prepare(kSound, 0x0C030000, 0x100);
    c.set(kTrigger, 2);
    c.set(0x6950, 1u << kVBlankIn);
    c.set(0x6954, 1u << 3);                                        // of the external ones, the expansion port
    c.set(kStart, 1);                                              // the program's word does not count now
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.raise(kVBlankOut);
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.raise(kVBlankIn);
    CHECK_EQ(c.get(kStart), 1u);
    c.bus.raise(kVBlankIn);                                        // it runs already
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kAicaDmaDone), 1u);
    c.set(kBytes, kOnce | 0x100);
    c.bus.raise(kExpansion);
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kAicaDmaDone), 2u);
    CHECK(c.sound.in_a_row(kSound));
    CHECK(c.sound.all() == c.memory(0x0C030000, 0x200));
    c.bus.raise(kVBlankIn);                                        // it has switched itself off
    CHECK_EQ(c.get(kStart), 0u);
}

TEST_CASE(switched_off) {
    Setup c;
    c.prepare(kSound, 0x0C040000, kOnce | 0x4000, true);
    c.set(kStart, 1);
    c.bus.advance(0x1008);
    c.set(kOn, 0);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kLeft), 0x3000u);
    c.bus.advance(0x10000);
    CHECK_EQ(c.count(kAicaDmaDone), 0u);
    CHECK(c.memory(0x0C040000, 0x1000) == given_from(kSound, 0x1000));
    CHECK_EQ(c.word(0x0C041000), 0u);
    CHECK((c.bus.code_writes == std::vector<std::pair<uint32_t, uint32_t>>{{0x0C040000, 0x1000}}));
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);
}

TEST_CASE(wrong_addresses) {
    Setup c;
    struct Row { uint32_t device, here; };
    static constexpr Row rows[] = {{0x0C000000, 0x0C030000}, {0x04000000, 0x0C030000}, {kSound, 0x00800000}, {kSound, 0x10000000}};
    for (uint32_t i = 0; i < 4; ++i) {                             // one for each channel: each has an error of its own
        c.prepare(rows[i].device, rows[i].here, kOnce | 0x100, false, i);
        c.set(kStart + i * 0x20, 1);
        CHECK_EQ(c.get(kStart + i * 0x20), 0u);
        CHECK_EQ(c.get(kOn + i * 0x20), 0u);
        CHECK_EQ(c.get(0x6908), 1u << (15 + i));
        c.set(0x6908, 0xFFFFFFFF);
    }
    c.bus.advance(100000);
    CHECK(c.sound.blocks.empty());

    c.set(kWindow, 0x46594047);                                    // 0x0C000000 to 0x0C7FFFFF
    c.prepare(kSound, 0x0C800000, kOnce | 0x100, false, 2);
    c.set(kStart + 0x40, 1);
    CHECK_EQ(c.get(0x6908), 1u << 17);
    c.set(0x6908, 0xFFFFFFFF);
    c.fill(0x0C7FFF00, 0x100);
    c.prepare(kSound, 0x0C7FFF00, kOnce | 0x200, false, 2);        // half of it has room
    c.set(kStart + 0x40, 1);
    c.bus.advance(0x100);
    CHECK_EQ(c.get(0x6908), 1u << 21);
    CHECK_EQ(c.get(kLeft + 0x20), 0u);
    CHECK(c.sound.all() == c.memory(0x0C7FFF00, 0x100));
    CHECK_EQ(c.count(kExt2DmaDone), 0u);
}

// The first 32 MiB of addresses come twice; and pictures may go from video memory to the expansion port.
TEST_CASE(other_places) {
    Setup c;
    c.fill(0x0C030000, 0x100);
    c.prepare(0x02000000 | kSound, 0x0C030000, kOnce | 0x100);
    c.set(kStart, 1);
    c.bus.advance(0x100);
    CHECK(c.sound.in_a_row(kSound));
    Recorder video(c.bus);
    c.bus.devices.add(0x04000000, 0x04000000, video, "video memory");
    c.prepare(0x14000000, 0x05200000, kOnce | 0x100, false, 3);
    c.set(kStart + 0x60, 1);
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kDevDmaDone), 1u);
    CHECK(c.port.all() == given_from(0x05200000, 0x100));
}

TEST_MAIN_BEGIN
RUN(to_sound_memory);
RUN(piece_after_piece);
RUN(to_main_memory);
RUN(all_four);
RUN(suspended);
RUN(started_by_an_event);
RUN(switched_off);
RUN(wrong_addresses);
RUN(other_places);
TEST_MAIN_END
