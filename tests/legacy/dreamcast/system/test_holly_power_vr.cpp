// Between main memory and the PowerVR2, both ways. One cycle for each byte.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {

constexpr uint32_t kChip = 0x7C00, kHere = 0x7C04, kBytes = 0x7C08, kDirection = 0x7C0C, kByEvent = 0x7C10, kOn = 0x7C14, kStart = 0x7C18, kWindow = 0x7C80;
constexpr uint32_t kChipReached = 0x7CF0, kHereReached = 0x7CF4, kLeft = 0x7CF8;

struct Setup : Rig {
    Setup() : chip(bus) {
        bus.devices.add(0x005F8000, 0x2000, chip, "PowerVR2");
        bus.devices.add(0x04000000, 0x04000000, chip, "video memory");
    }
    Recorder chip;

    void prepare(uint32_t at, uint32_t here, uint32_t bytes, bool to_memory = false) {
        set(kChip, at);
        set(kHere, here);
        set(kBytes, bytes);
        set(kDirection, to_memory);
        set(kOn, 1);
    }
};

}  // namespace

TEST_CASE(a_palette) {
    Setup c;
    c.fill(0x0C060000, 0x1000);
    c.prepare(0x005F9000, 0x0C060000, 0x1000);
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 1u);
    c.bus.advance(0x20);
    CHECK_EQ(c.get(kLeft), 0x1000u - 0x20);
    CHECK_EQ(c.get(kChipReached), 0x005F9020u);
    CHECK_EQ(c.get(kHereReached), 0x0C060020u);
    CHECK_EQ(c.until(kPvrDmaDone, 100000), uint64_t(0x1000 - 0x20));
    CHECK_EQ(c.get(0x6900), 1u << 11);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kLeft), 0u);
    CHECK(c.chip.in_a_row(0x005F9000));
    CHECK(c.chip.all() == c.memory(0x0C060000, 0x1000));
    CHECK(c.bus.code_writes.empty());

    c.chip.blocks.clear();                                         // its registers are as the program left them: the same once more
    CHECK_EQ(c.get(kChip), 0x005F9000u);
    CHECK_EQ(c.get(kHere), 0x0C060000u);
    CHECK_EQ(c.get(kBytes), 0x1000u);
    CHECK_EQ(c.get(kOn), 1u);
    c.set(kStart, 1);
    CHECK_EQ(c.until(kPvrDmaDone, 100000), uint64_t(0x1000));
    CHECK(c.chip.all() == c.memory(0x0C060000, 0x1000));
}

TEST_CASE(a_picture_back) {
    Setup c;
    c.prepare(0x05200000, 0x0C070000, 0x8000, true);
    c.set(kStart, 1);
    CHECK_EQ(c.until(kPvrDmaDone, 100000), uint64_t(0x8000));
    CHECK(c.memory(0x0C070000, 0x8000) == given_from(0x05200000, 0x8000));
    CHECK_EQ(c.word(0x0C078000), 0u);
    CHECK((c.bus.code_writes == std::vector<std::pair<uint32_t, uint32_t>>{{0x0C070000, 0x8000}}));
}

TEST_CASE(started_by_an_event) {
    Setup c;
    c.fill(0x0C060000, 0x100);
    c.prepare(0x04000000, 0x0C060000, 0x100);
    c.set(kByEvent, 1);
    c.set(0x6940, 1u << kRenderDoneTsp);
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.raise(kRenderDoneVideo);
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.raise(kRenderDoneTsp);
    CHECK_EQ(c.get(kStart), 1u);
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kPvrDmaDone), 1u);
    c.set(0x6944, 1u << 1);
    c.bus.raise(kAica);
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kPvrDmaDone), 2u);
    c.set(kOn, 0);
    c.bus.raise(kRenderDoneTsp);
    c.bus.advance(0x100);
    CHECK_EQ(c.count(kPvrDmaDone), 2u);
}

TEST_CASE(switched_off) {
    Setup c;
    c.fill(0x0C060000, 0x1000);
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);                                   // not even on
    c.prepare(0x04000000, 0x0C060000, 0x1000);
    c.set(kStart, 1);
    c.bus.advance(0x400);
    c.set(kOn, 0);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kLeft), 0xC00u);
    c.bus.advance(0x10000);
    CHECK_EQ(c.chip.all().size(), size_t(0x400));
    CHECK_EQ(c.count(kPvrDmaDone), 0u);
}

TEST_CASE(wrong_addresses) {
    Setup c;
    c.prepare(0x04000000, 0x05000000, 0x100);                      // from one side of the chip to the other
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(0x6908), 1u << 6);
    c.set(0x6908, 0xFFFFFFFF);
    c.set(kWindow, 0x67024047);                                    // 0x0C000000 to 0x0C7FFFFF
    c.prepare(0x04000000, 0x0C800000, 0x100);
    c.set(kStart, 1);
    CHECK_EQ(c.get(0x6908), 1u << 6);
    c.set(0x6908, 0xFFFFFFFF);
    c.fill(0x0C7FFFC0, 0x40);
    c.prepare(0x04000000, 0x0C7FFFC0, 0x100);
    c.set(kStart, 1);
    c.bus.advance(0x100);
    CHECK_EQ(c.get(0x6908), 1u << 7);
    CHECK_EQ(c.count(kPvrDmaDone), 0u);
    CHECK(c.chip.all() == c.memory(0x0C7FFFC0, 0x40));
}

TEST_MAIN_BEGIN
RUN(a_palette);
RUN(a_picture_back);
RUN(started_by_an_event);
RUN(switched_off);
RUN(wrong_addresses);
TEST_MAIN_END
