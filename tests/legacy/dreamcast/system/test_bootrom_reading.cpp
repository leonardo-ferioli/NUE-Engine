// Sectors through the boot ROM: whole reads and streams, when they arrive, what the program hears meanwhile, and what is left when something goes wrong. The drive reads a thousand sectors a second and moves a byte in each
// cycle (round_times), so every moment is counted by hand.
#include "bootrom_support.hpp"
#include "nue_test.h"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using namespace nue::legacy::dreamcast::system::bootrom;

TEST_CASE(a_whole_read) {
    ServiceRig rig;
    const int32_t id = rig.send(kReadDma, {45150, 20, kBuffer, 0});
    rig.bus.advance(12345);                                        // nothing begins before the program lets the ROM work
    CHECK(rig.disc.asked.empty());
    rig.work();
    CHECK_EQ(rig.check(id), kWorking);
    CHECK_EQ(rig.words[2], 0u);
    CHECK_EQ(rig.words[3], 1u);                                    // it waits for a transfer
    rig.bus.advance(kSeekTime + 8 * kSectorTime - 1);
    CHECK_EQ(rig.check(id), kWorking);
    CHECK_EQ(rig.words[2], 0u);
    rig.bus.advance(1);
    CHECK_EQ(rig.check(id), kWorking);
    CHECK_EQ(rig.words[2], 8u * 2048);                             // the program can see how far it is
    CHECK(rig.memory(kBufferInside, 8 * 2048) == sectors_of(rig.disc, 45150, 8));
    rig.bus.advance(12 * kSectorTime - 1);
    CHECK_EQ(rig.check(id), kWorking);
    CHECK_EQ(rig.words[2], 16u * 2048);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 0u);
    rig.bus.advance(1);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 1u);
    CHECK_EQ(rig.check(id), kDone);
    CHECK_EQ(rig.words[0], 0u);
    CHECK_EQ(rig.words[2], 20u * 2048);
    CHECK_EQ(rig.words[3], 0u);
    CHECK(rig.memory(kBufferInside, 20 * 2048) == sectors_of(rig.disc, 45150, 20));
    CHECK(rig.untouched(kBufferInside + 20 * 2048, 2048));
    CHECK_EQ(rig.bus.code_writes.size(), size_t(1));
    CHECK(rig.bus.code_writes.front() == std::make_pair(kBufferInside, 20u * 2048));

    // What comes next on the disc is on its way already. The processor's own reading makes no interrupt.
    const int32_t next = rig.send(kReadPio, {45170, 2, kBuffer, 0});
    rig.work();
    rig.bus.advance(2 * kSectorTime - 1);
    CHECK_EQ(rig.check(next), kWorking);
    CHECK_EQ(rig.words[3], 0u);
    rig.bus.advance(1);
    CHECK_EQ(rig.check(next), kDone);
    CHECK(rig.memory(kBufferInside, 2 * 2048) == sectors_of(rig.disc, 45170, 2));
    CHECK_EQ(rig.bus.count(kGdDmaDone), 1u);
}

TEST_CASE(in_no_time) {
    system::GdDriveSettings s = round_times();
    s.instant = true;
    ServiceRig rig(gd_rom(), s);
    const int32_t id = rig.send(kReadDma, {45150, 100, kBuffer, 0});
    rig.work();
    CHECK_EQ(rig.bus.now(), uint64_t(0));
    CHECK_EQ(rig.bus.count(kGdDmaDone), 1u);
    CHECK_EQ(rig.check(id), kDone);
    CHECK(rig.memory(kBufferInside, 100 * 2048) == sectors_of(rig.disc, 45150, 100));

    const int32_t stream = rig.send(kStreamDma, {45150, 2});
    rig.work();
    CHECK_EQ(rig.services.transfer(stream, kBuffer + 0x100000, 4096, true), 0);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 2u);
    CHECK_EQ(rig.check(stream), kDone);
    CHECK(rig.memory(kBufferInside + 0x100000, 4096) == sectors_of(rig.disc, 45150, 2));
}

TEST_CASE(the_bus_can_be_the_slower_one) {
    system::GdDriveSettings s = round_times();
    s.bus_rate = uint32_t(kClock / 1000);                          // a thousand cycles for a byte
    ServiceRig rig(gd_rom(), s);
    const int32_t id = rig.send(kReadPio, {45150, 1, kBuffer, 0});
    rig.work();
    rig.bus.advance(2048 * 1000 - 1);
    CHECK_EQ(rig.check(id), kWorking);
    rig.bus.advance(1);
    CHECK_EQ(rig.check(id), kDone);
}

TEST_CASE(other_sizes_of_sectors) {
    struct { uint32_t bytes, offset; } const sizes[] = {{2352, 0}, {2340, 12}, {2336, 16}, {2324, 24}};
    ServiceRig rig(written_cd());
    LogOfHolly log;
    for (const auto& size : sizes) {
        uint32_t mode[4] = {0, 0x1000, 512, size.bytes};
        CHECK_EQ(rig.services.sector_mode(mode), 0);
        uint32_t asked[4] = {1, 0, 0, 0};
        CHECK_EQ(rig.services.sector_mode(asked), 0);
        CHECK_EQ(asked[1], 0x1000u);
        CHECK_EQ(asked[2], 512u);
        CHECK_EQ(asked[3], size.bytes);
        CHECK_EQ(rig.run(kReadDma, {11860, 2, kBuffer, 0}), kDone);
        CHECK_EQ(rig.words[2], 2 * size.bytes);
        for (uint32_t i = 0; i < 2; ++i) {
            uint8_t whole[2352];
            CHECK(rig.disc.read_raw(11860 + i, whole));
            CHECK(rig.memory(kBufferInside + i * size.bytes, size.bytes) == std::vector<uint8_t>(whole + size.offset, whole + size.offset + size.bytes));
        }
    }
    // Music as it lies on the disc.
    uint32_t mode[4] = {0, 0x1000, 0, 2352};
    CHECK_EQ(rig.services.sector_mode(mode), 0);
    CHECK_EQ(rig.run(kReadPio, {200, 1, kBuffer, 0}), kDone);
    CHECK_EQ(int16_t(rig.bus.read(kBufferInside + 4 * 100, 2)), left_sample(200, 100));

    for (int i = 0; i < 2; ++i) {
        uint32_t strange[4] = {0, 0x2000, 1024, 2000};
        CHECK_EQ(rig.services.sector_mode(strange), -1);
    }
    CHECK_EQ(log.with("sectors of 2000 bytes"), 1u);
    uint32_t neither[4] = {2, 0x2000, 1024, 2048};
    CHECK_EQ(rig.services.sector_mode(neither), -1);
    uint32_t kept[4] = {1, 0, 0, 0};
    CHECK_EQ(rig.services.sector_mode(kept), 0);
    CHECK_EQ(kept[3], 2352u);
}

TEST_CASE(what_cannot_be_read) {
    ServiceRig rig;
    for (uint32_t command : {kReadPio, kReadDma, kStreamDma, kStreamPio, kStreamDmaEx, kStreamPioEx}) {
        CHECK(rig.failed(command, {549300, 1, kBuffer, 0}, 5, 0x21));                           // behind the last track
        CHECK(rig.failed(command, {100, 1, kBuffer, 0}, 5, 0x21));
        CHECK(rig.failed(command, {800, 1, kBuffer, 0}, 5, 0x64));                              // music
        CHECK_EQ(rig.run(command, {45150, 0, kBuffer, 0}), kDone);                              // nothing at all
        CHECK_EQ(rig.words[2], 0u);
    }
    CHECK(rig.bus.raised.empty());
    CHECK(rig.untouched(kBufferInside, 2048));

    rig.disc.scratched.insert(45160);
    CHECK(rig.failed(kReadDma, {45150, 20, kBuffer, 0}, 3, 0x11));
    CHECK_EQ(rig.words[2], 10u * 2048);                            // what was in front of it is there
    CHECK(rig.memory(kBufferInside, 10 * 2048) == sectors_of(rig.disc, 45150, 10));
    CHECK(rig.untouched(kBufferInside + 10 * 2048, 2048));
    CHECK(rig.bus.raised.empty());
    CHECK(rig.bus.code_writes.back() == std::make_pair(kBufferInside, 10u * 2048));
    CHECK_EQ(rig.run(kReadDma, {45161, 1, kBuffer, 0}), kDone);
}

TEST_CASE(a_stream_in_pieces) {
    ServiceRig rig;
    const int32_t id = rig.send(kStreamDma, {45150, 4});
    CHECK_EQ(rig.services.transfer(id, kBuffer, 2048, true), -1);  // it has not begun
    rig.work();
    CHECK_EQ(rig.check(id), kStreaming);
    CHECK_EQ(rig.words[3], 0u);
    uint32_t left = 0;
    CHECK_EQ(rig.services.check_transfer(id, &left, true), 0);
    CHECK_EQ(left, 8192u);

    // 3000 bytes: the second sector is needed for them.
    CHECK_EQ(rig.services.transfer(id, kBuffer, 3000, true), 0);
    CHECK_EQ(rig.services.transfer(id, kBuffer, 1000, true), -1);  // one after the other
    CHECK_EQ(rig.check(id), kStreaming);
    CHECK_EQ(rig.words[3], 1u);
    CHECK_EQ(rig.services.check_transfer(id, &left, true), 1);
    CHECK_EQ(left, 8192u);
    CHECK(rig.services.dma_ended(0x8C013000, 7) == GuestCall{});   // nothing has ended
    rig.bus.advance(kSeekTime + 2 * kSectorTime - 1);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 0u);
    rig.bus.advance(1);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 1u);
    const std::vector<uint8_t> all = sectors_of(rig.disc, 45150, 4);
    CHECK(rig.memory(kBufferInside, 3000) == part(all, 0, 3000));
    CHECK(rig.untouched(kBufferInside + 3000, 100));
    CHECK_EQ(rig.services.check_transfer(id, &left, true), 0);
    CHECK_EQ(left, 5192u);
    CHECK_EQ(rig.check(id), kStreaming);
    CHECK_EQ(rig.words[2], 3000u);

    // In the interrupt the program hands the ROM a function, which is called once for each piece, and takes Holly's flag away.
    rig.flags.blocks.clear();
    CHECK(rig.services.dma_ended(0x8C013000, 7) == (GuestCall{0x8C013000, 7}));
    CHECK(rig.services.dma_ended(0x8C013000, 7) == GuestCall{});
    CHECK_EQ(rig.flags.blocks.size(), size_t(2));
    CHECK(rig.flags.blocks[0].bytes == std::vector<uint8_t>({0x00, 0x40, 0x00, 0x00}));

    CHECK_EQ(rig.services.transfer(id, kBuffer, 5193, true), -1);  // more than there is
    CHECK_EQ(rig.services.transfer(id, kBuffer, 0, true), -1);
    CHECK_EQ(rig.services.transfer(id + 1, kBuffer, 100, true), -1);
    CHECK_EQ(rig.services.transfer(id, kBuffer, 100, false), -1);  // that is for the other kind
    CHECK_EQ(rig.services.check_transfer(id, &left, false), -1);
    CHECK_EQ(rig.services.check_transfer(id + 1, &left, true), -1);

    // What is left of the second sector comes from the drive's memory, as fast as the bus is.
    CHECK_EQ(rig.services.transfer(id, kBuffer + 3000, 1000, true), 0);
    rig.bus.advance(999);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 1u);
    rig.bus.advance(1);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 2u);

    CHECK_EQ(rig.services.transfer(id, kBuffer + 4000, 4192, true), 0);
    rig.bus.advance(kClock);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 3u);
    CHECK(rig.memory(kBufferInside, 8192) == all);
    CHECK_EQ(rig.services.check_transfer(id, &left, true), 0);     // the number is good until the program has heard of the end
    CHECK_EQ(left, 0u);
    CHECK_EQ(rig.services.transfer(id, kBuffer, 4, true), -1);
    CHECK_EQ(rig.check(id), kDone);
    CHECK_EQ(rig.words[2], 8192u);
    CHECK_EQ(rig.services.check_transfer(id, &left, true), -1);
    CHECK(rig.services.dma_ended(0x8C013000, 8) == (GuestCall{0x8C013000, 8}));
    CHECK_EQ(rig.bus.code_writes.size(), size_t(3));
    CHECK(rig.calls.empty());
}

TEST_CASE(a_stream_that_the_processor_reads) {
    ServiceRig rig;
    rig.services.pio_callback(0x8C013000, 5);
    const int32_t id = rig.send(kStreamPio, {45150, 3});
    rig.work();
    CHECK_EQ(rig.services.transfer(id, kBuffer, 4096, true), -1);
    CHECK_EQ(rig.services.transfer(id, kBuffer, 0, false), 0);     // it may ask for nothing
    CHECK_EQ(rig.services.transfer(id, kBuffer, 4096, false), 0);
    CHECK_EQ(rig.check(id), kWorking);
    uint32_t left = 0;
    CHECK_EQ(rig.services.check_transfer(id, &left, false), 1);
    CHECK_EQ(left, 6144u);
    rig.bus.advance(kSeekTime + 2 * kSectorTime - 1);
    rig.work();
    CHECK(rig.calls.empty());
    CHECK(rig.untouched(kBufferInside, 4096));
    rig.bus.advance(1);
    CHECK(rig.untouched(kBufferInside, 4096));                     // the processor does it when the program lets it
    rig.work();
    const std::vector<uint8_t> all = sectors_of(rig.disc, 45150, 3);
    CHECK(rig.memory(kBufferInside, 4096) == part(all, 0, 4096));
    CHECK_EQ(rig.calls.size(), size_t(1));
    CHECK(rig.calls.front() == (GuestCall{0x8C013000, 5}));
    CHECK_EQ(rig.check(id), kStreaming);

    CHECK_EQ(rig.services.transfer(id, kBuffer + 4096, 2048, false), 0);
    rig.bus.advance(kClock);
    CHECK_EQ(rig.services.check_transfer(id, &left, false), 0);    // asking lets it work, too
    CHECK_EQ(left, 0u);
    rig.work();
    CHECK_EQ(rig.calls.size(), size_t(1));                         // not after the last one
    CHECK(rig.memory(kBufferInside, 6144) == all);
    CHECK_EQ(rig.check(id), kStreaming);                           // once more, and then it has ended
    CHECK_EQ(rig.check(id), kDone);
    CHECK_EQ(rig.words[2], 6144u);
    CHECK(rig.bus.raised.empty());
}

TEST_CASE(called_from_within_the_call) {
    // The program's function lets the ROM work itself: the next piece comes, and the call for it when this one is over.
    system::GdDriveSettings s = round_times();
    s.instant = true;
    ServiceRig rig(gd_rom(), s);
    rig.services.pio_callback(0x8C013000, 5);
    const int32_t id = rig.send(kStreamPio, {45150, 3});
    rig.work();
    CHECK_EQ(rig.services.transfer(id, kBuffer, 2048, false), 0);
    CHECK(rig.services.serve() == (GuestCall{0x8C013000, 5}));
    CHECK_EQ(rig.services.transfer(id, kBuffer + 2048, 2048, false), 0);
    CHECK(rig.services.serve() == GuestCall{});
    CHECK(rig.memory(kBufferInside, 4096) == sectors_of(rig.disc, 45150, 2));
    rig.services.called();
    CHECK(rig.services.serve() == (GuestCall{0x8C013000, 5}));
    rig.services.called();
    CHECK(rig.services.serve() == GuestCall{});
}

TEST_CASE(without_the_calls) {
    system::BootRomSettings how;
    how.calls_after_pieces = false;
    ServiceRig rig(gd_rom(), round_times(), how);
    rig.services.pio_callback(0x8C013000, 5);
    const int32_t id = rig.send(kStreamPioEx, {45150, 2});
    rig.work();
    CHECK_EQ(rig.services.transfer(id, kBuffer, 2048, false), 0);
    rig.bus.advance(kClock);
    rig.work();
    CHECK(rig.memory(kBufferInside, 2048) == sectors_of(rig.disc, 45150, 1));
    CHECK(rig.calls.empty());
}

TEST_CASE(a_stream_that_breaks) {
    for (uint32_t command : {kStreamDmaEx, kStreamPioEx}) {
        ServiceRig rig;
        const bool dma = command == kStreamDmaEx;
        rig.disc.scratched.insert(45151);
        const int32_t id = rig.send(command, {45150, 4});
        rig.work();
        CHECK_EQ(rig.services.transfer(id, kBuffer, 4096, dma), 0);
        rig.bus.advance(kClock);
        rig.work();
        CHECK(rig.memory(kBufferInside, 2048) == sectors_of(rig.disc, 45150, 1));
        CHECK(rig.untouched(kBufferInside + 2048, 2048));
        uint32_t left = 0;
        CHECK_EQ(rig.services.check_transfer(id, &left, dma), -1);
        CHECK_EQ(rig.check(id), kFailed);
        CHECK_EQ(rig.words[0], 3u);
        CHECK_EQ(rig.words[1], 0x11u);
        CHECK_EQ(rig.words[2], 2048u);
        CHECK(rig.bus.raised.empty());
    }
}

TEST_CASE(into_the_cache) {
    // A program that uses the processor's cache as memory: no bus reaches it.
    ServiceRig rig;
    std::vector<uint8_t> came(2048);
    rig.services.write_inside = [&](uint32_t address, const uint8_t* bytes, uint32_t count) {
        CHECK(address >= 0x7C000000 && address - 0x7C000000 + count <= came.size());
        std::copy_n(bytes, count, came.begin() + (address - 0x7C000000));
    };
    CHECK_EQ(rig.run(kReadPio, {45151, 1, 0x7C000000, 0}), kDone);
    CHECK(came == sectors_of(rig.disc, 45151, 1));
    CHECK(rig.bus.code_writes.empty());
}

TEST_MAIN_BEGIN
    RUN(a_whole_read);
    RUN(in_no_time);
    RUN(the_bus_can_be_the_slower_one);
    RUN(other_sizes_of_sectors);
    RUN(what_cannot_be_read);
    RUN(a_stream_in_pieces);
    RUN(a_stream_that_the_processor_reads);
    RUN(called_from_within_the_call);
    RUN(without_the_calls);
    RUN(a_stream_that_breaks);
    RUN(into_the_cache);
TEST_MAIN_END
