// Channel 2: which door the bytes go through, in which order, how long it takes, and what the registers say on the way. One cycle for each byte.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {

constexpr uint32_t kTo = 0x6800, kBytes = 0x6804, kStart = 0x6808;

struct Setup : Rig {
    explicit Setup(const system::HollySettings& settings = one_cycle_a_byte()) : Rig(settings), accelerator(bus), video(bus) {
        bus.devices.add(0x10000000, 0x04000000, accelerator, "tile accelerator");
        bus.devices.add(0x04000000, 0x04000000, video, "video memory");
        holly.set_channel2(&chip);
    }
    Recorder accelerator, video;
    ChipChannel2 chip;

    void start(uint32_t from, uint32_t to, uint32_t bytes) {
        chip.from = from;
        set(kTo, to);
        set(kBytes, bytes);
        set(kStart, 1);
    }
};

}  // namespace

TEST_CASE(polygons) {
    Setup c;
    c.fill(0x0C010000, 0x9000);
    c.start(0x0C010000, 0x10000000, 0x9000);
    CHECK_EQ(c.get(kStart), 1u);
    c.bus.advance(1000);
    CHECK_EQ(c.get(kBytes), 0x9000u - 992);                        // it counts down in steps of 32
    c.bus.advance(0x9000 - 1001);
    CHECK_EQ(c.count(kCh2DmaDone), 0u);
    CHECK_EQ(c.get(kStart), 1u);
    CHECK(c.chip.ended.empty());
    c.bus.advance(1);
    CHECK_EQ(c.count(kCh2DmaDone), 1u);
    CHECK_EQ(c.get(0x6900), 1u << 19);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kBytes), 0u);
    CHECK_EQ(c.get(kTo), 0x10000000u);                             // the door stays where it is
    CHECK(c.accelerator.at_one_address(0x10000000));
    CHECK(c.accelerator.all() == c.memory(0x0C010000, 0x9000));
    CHECK_EQ(c.chip.ended.size(), size_t(1));
    CHECK_EQ(c.chip.ended[0], 0x9000u);
    CHECK(c.video.blocks.empty());
    CHECK(c.bus.code_writes.empty());                              // nothing arrived in main memory
}

TEST_CASE(the_picture_converter) {
    Setup c;
    c.fill(kMemory, 384 * 2);
    c.start(kMemory, 0x10800000, 384);
    c.bus.advance(384);
    c.start(kMemory + 384, 0x12800000, 384);                       // the same place once more
    c.bus.advance(384);
    CHECK_EQ(c.count(kCh2DmaDone), 2u);
    CHECK(c.accelerator.at_one_address(0x10800000));
    CHECK(c.accelerator.all() == c.memory(kMemory, 384 * 2));
}

TEST_CASE(textures) {
    struct Row { uint32_t mode0, mode1, to, video, after; };
    static constexpr Row rows[] = {
        {0, 1, 0x11200100, 0x04200100, 0x11205100}, {1, 0, 0x11200100, 0x05200100, 0x11205100}, {1, 0, 0x13200100, 0x04200100, 0x13205100}, {0, 1, 0x13200100, 0x05200100, 0x13205100},
    };
    for (const Row& row : rows) {
        Setup c;
        c.fill(0x0C020000, 0x5000);
        c.set(0x6884, row.mode0);
        c.set(0x6888, row.mode1);
        c.start(0x0C020000, row.to, 0x5000);
        c.bus.advance(100);
        CHECK_EQ(c.get(kTo), row.to + 96);
        CHECK_EQ(c.until(kCh2DmaDone, 0x5000), uint64_t(0x5000 - 100));
        CHECK(c.video.in_a_row(row.video));
        CHECK(c.video.all() == c.memory(0x0C020000, 0x5000));
        CHECK(c.accelerator.blocks.empty());
        CHECK_EQ(c.get(kTo), row.after);
    }
}

// Video memory has 8 MiB, twice in the 16 that a texture's address can name. No block goes across its end.
TEST_CASE(textures_at_the_end) {
    Setup c;
    c.fill(kMemory, 128);
    c.start(kMemory, 0x117FFFE0, 64);
    c.bus.advance(64);
    CHECK_EQ(c.video.blocks.size(), size_t(2));
    CHECK_EQ(c.video.blocks[0].address, 0x047FFFE0u);
    CHECK_EQ(c.video.blocks[1].address, 0x04800000u);
    CHECK(c.video.all() == c.memory(kMemory, 64));
    c.video.blocks.clear();
    c.start(kMemory + 64, 0x11FFFFE0, 64);
    c.bus.advance(64);
    CHECK_EQ(c.video.blocks.size(), size_t(2));
    CHECK_EQ(c.video.blocks[0].address, 0x04FFFFE0u);
    CHECK_EQ(c.video.blocks[1].address, 0x04000000u);
    CHECK_EQ(c.get(kTo), 0x11000020u);
}

TEST_CASE(refused) {
    Setup c;
    LogOfHolly log;
    c.fill(kMemory, 64);
    c.chip.switched_on = false;
    c.start(kMemory, 0x10000000, 64);
    c.start(kMemory, 0x10000000, 64);
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.advance(1000);
    CHECK(c.accelerator.blocks.empty());
    CHECK(c.chip.ended.empty());
    CHECK_EQ(c.count(kCh2DmaDone), 0u);
    CHECK_EQ(c.get(kBytes), 64u);
    CHECK_EQ(log.with("DMAOR"), 1u);
    c.chip.switched_on = true;
    c.set(kStart, 1);
    c.bus.advance(64);
    CHECK_EQ(c.count(kCh2DmaDone), 1u);
    CHECK(c.accelerator.all() == c.memory(kMemory, 64));

    Rig alone;                                                     // and without a channel at all
    alone.set(kStart, 1);
    alone.bus.advance(1000);
    CHECK_EQ(alone.count(kCh2DmaDone), 0u);
}

TEST_CASE(stopped_by_the_program) {
    Setup c;
    c.fill(kMemory, 0x8000);
    c.start(kMemory, 0x10000000, 0x8000);
    c.bus.advance(0x5000);
    c.set(kStart, 0);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kBytes), 0x3000u);
    c.bus.advance(0x10000);
    CHECK_EQ(c.accelerator.all().size(), size_t(0x5000));
    CHECK_EQ(c.count(kCh2DmaDone), 0u);
    CHECK(c.chip.ended.empty());
    c.start(kMemory, 0x11000000, 0x8000);                          // a texture: its address says how far it came
    c.bus.advance(0x1010);
    c.set(kStart, 0);
    CHECK_EQ(c.get(kTo), 0x11001000u);
    CHECK_EQ(c.get(kBytes), 0x7000u);
    CHECK(c.video.all() == c.memory(kMemory, 0x1000));
}

// A second start while it runs changes nothing.
TEST_CASE(started_twice) {
    Setup c;
    c.fill(kMemory, 0x100);
    c.start(kMemory, 0x10000000, 0x100);
    c.bus.advance(0x80);
    c.set(kStart, 1);
    c.bus.advance(0x80);
    CHECK_EQ(c.count(kCh2DmaDone), 1u);
    c.bus.advance(0x1000);
    CHECK_EQ(c.count(kCh2DmaDone), 1u);
    CHECK_EQ(c.accelerator.all().size(), size_t(0x100));
}

// A length of 0 is all of memory; and memory repeats, so that a transfer from its middle comes to its beginning.
TEST_CASE(all_of_memory) {
    system::HollySettings at_once = one_cycle_a_byte(0x40000);
    at_once.rates.channel2 = 0;
    Setup c(at_once);
    c.fill(kMemory, 0x20000);
    c.fill(0x0CFE0000, 0x20000);
    c.start(0x0C800000, 0x10000000, 0);
    c.bus.advance(100);
    CHECK_EQ(c.count(kCh2DmaDone), 1u);
    const std::vector<uint8_t> all = c.accelerator.all();
    CHECK_EQ(all.size(), size_t(0x01000000));
    const std::vector<uint8_t> end = c.memory(0x0CFE0000, 0x20000), begin = c.memory(kMemory, 0x20000);
    CHECK(all.size() == 0x01000000 && std::equal(end.begin(), end.end(), all.begin() + 0x7E0000));
    CHECK(all.size() == 0x01000000 && std::equal(begin.begin(), begin.end(), all.begin() + 0x800000));

    Setup across;
    across.fill(kMemory, 64);
    across.fill(0x0CFFFFC0, 64);
    across.start(0x0CFFFFC0, 0x10000000, 128);
    across.bus.advance(128);
    CHECK(across.accelerator.at_one_address(0x10000000));
    CHECK(across.accelerator.all() == across.memory(0x0CFFFFC0, 128));
}

TEST_CASE(gone_with_the_reset) {
    Setup c;
    c.fill(kMemory, 0x8000);
    c.start(kMemory, 0x10000000, 0x8000);
    c.bus.advance(100);
    c.holly.reset();
    c.bus.advance(0x10000);
    CHECK_EQ(c.count(kCh2DmaDone), 0u);
    CHECK(c.accelerator.blocks.empty());
    CHECK_EQ(c.get(kStart), 0u);
}

TEST_MAIN_BEGIN
RUN(polygons);
RUN(the_picture_converter);
RUN(textures);
RUN(textures_at_the_end);
RUN(refused);
RUN(stopped_by_the_program);
RUN(started_twice);
RUN(all_of_memory);
RUN(gone_with_the_reset);
TEST_MAIN_END
