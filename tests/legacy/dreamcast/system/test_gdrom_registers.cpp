// The drive as a program finds it that does not ask the boot ROM: its ATA registers, packets, bytes through the data register and by Holly's transfer. The order of states and interrupts is ATA/ATAPI's for a device with
// packets; the fields of the packets are those of the register descriptions that the README names. Bytes are compared with what the disc of the test has, times are counted by hand.
#include "gdrom_support.hpp"
#include "nue_test.h"

#include "gdrom/security.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using nue::legacy::dreamcast::system::GdDriveState;

namespace {

using Packet = std::array<uint8_t, 12>;
constexpr uint32_t kControl = 0x18, kData = 0x80, kError = 0x84, kFeatures = 0x84, kReason = 0x88, kSector = 0x8C, kLow = 0x90, kHigh = 0x94, kSelect = 0x98, kStatus = 0x9C;

Packet read_packet(uint32_t fad, uint32_t count) { return {0x30, 0x20, uint8_t(fad >> 16), uint8_t(fad >> 8), uint8_t(fad), 0, 0, 0, uint8_t(count >> 16), uint8_t(count >> 8), uint8_t(count), 0}; }

// Sends it and takes the answer. The state at the end stays to be read.
std::vector<uint8_t> ask(DriveRig& rig, const Packet& packet) {
    rig.send(packet);
    return rig.take();
}
bool good(DriveRig& rig) { return rig.alternate() == 0x50 && rig.in(kReason) == 3; }

// "Request error": key, code, qualifier.
uint32_t error(DriveRig& rig) {
    const std::vector<uint8_t> e = ask(rig, {0x13, 0, 0, 0, 10});
    if (e.size() != 10 || e[0] != 0xF0) return 0xFFFFFFFF;
    return uint32_t(e[2]) << 16 | uint32_t(e[8]) << 8 | e[9];
}

}  // namespace

TEST_CASE(who_it_is) {
    DriveRig rig;
    CHECK_EQ(rig.in(kLow), 0x14u);                                 // a device with packets
    CHECK_EQ(rig.in(kHigh), 0xEBu);
    CHECK_EQ(rig.in(kSector), 0x81u);                              // a GD-ROM, at rest
    CHECK_EQ(rig.status(), 0x50u);
    CHECK(!rig.interrupt());

    rig.out(kStatus, 0xA1);
    std::vector<uint32_t> pieces;
    const std::vector<uint8_t> who = rig.take(&pieces);
    CHECK_EQ(pieces.size(), 1u);
    CHECK_EQ(who.size(), 80u);
    if (who.size() == 80) {
        CHECK(std::string(who.begin() + 0x10, who.begin() + 0x20) == "SE              ");
        CHECK(std::string(who.begin() + 0x20, who.begin() + 0x30) == "CD-ROM DRIVE    ");
    }
    rig.out(kStatus, 0xEC);                                        // the question to a hard disk
    CHECK(rig.interrupt());
    CHECK_EQ(rig.in(kError) & 0x04, 0x04u);
    CHECK_EQ(rig.in(kHigh) << 8 | rig.in(kLow), 0xEB14u);
    CHECK_EQ(rig.status(), 0x51u);
    CHECK(!rig.interrupt());                                       // reading the state ends it
    rig.out(kStatus, 0x90);
    CHECK_EQ(rig.in(kError), 1u);
    rig.out(kStatus, 0x42);
    CHECK_EQ(rig.status(), 0x51u);
    CHECK_EQ(rig.in(kError), 0x54u);
    rig.out(kStatus, 0x00);
    CHECK(rig.interrupt());
    CHECK_EQ(rig.status() & 1, 1u);
    rig.out(kStatus, 0xEF);
    CHECK_EQ(rig.status(), 0x50u);

    rig.out(kSelect, 0xB0);                                        // there is no second one
    CHECK_EQ(rig.status(), 0u);
    rig.out(kStatus, 0xA1);
    CHECK(!rig.interrupt());
    rig.out(kSelect, 0xA0);
    CHECK_EQ(rig.status(), 0x50u);
}

TEST_CASE(what_is_wrong) {
    DriveRig rig;
    ask(rig, {0x00});
    CHECK(good(rig));
    CHECK_EQ(error(rig), 0u);
    LogOfHolly log;
    CHECK(ask(rig, {0x99}).empty());
    CHECK_EQ(rig.alternate(), 0x51u);
    CHECK_EQ(rig.in(kError), 0x50u);
    ask(rig, {0x99});
    CHECK_EQ(log.with("packet command 99"), 1u);
    CHECK_EQ(error(rig), 0x052000u);
    CHECK_EQ(error(rig), 0u);                                      // told once

    TestDisc second = written_cd();
    rig.drive.open_lid();
    CHECK_EQ(rig.in(kSector), 0x06u);
    ask(rig, {0x00});
    CHECK_EQ(rig.alternate(), 0x51u);
    CHECK_EQ(error(rig), 0x023A00u);
    rig.drive.close_lid(&second);
    CHECK_EQ(rig.in(kSector), 0x20u);                              // busy, and not a GD-ROM
    rig.bus.advance(kSpinUpTime);
    CHECK_EQ(rig.in(kSector), 0x21u);
    ask(rig, {0x14, 0, 0, 1, 0x98});
    CHECK_EQ(rig.alternate(), 0x51u);
    CHECK_EQ(error(rig), 0x062800u);                               // it is another one
    CHECK_EQ(ask(rig, {0x14, 0, 0, 1, 0x98}).size(), 408u);
    ask(rig, {0x14, 1, 0, 1, 0x98});                               // a CD has no second area
    CHECK_EQ(error(rig), 0x052400u);
}

TEST_CASE(state_and_mode) {
    DriveRig rig;
    CHECK(ask(rig, {0x20, 1, 0, 0x02, 0xEE, 0, 3, 0, 0, 0x03, 0xE8}).empty());                  // 750 to 1000, four times
    CHECK(good(rig));
    rig.bus.advance(music(12));
    const std::vector<uint8_t> all = ask(rig, {0x10, 0, 0, 0, 10});
    CHECK(all == std::vector<uint8_t>({3, 0x83, 0x01, 2, 1, 0, 0x02, 0xFA, 0, 0}));
    CHECK(ask(rig, {0x10, 0, 4, 0, 4}) == std::vector<uint8_t>({1, 0, 0x02, 0xFA}));            // a part of it

    std::vector<uint8_t> mode = ask(rig, {0x11, 0, 0, 0, 32});
    CHECK_EQ(mode.size(), 32u);
    if (mode.size() != 32) return;
    CHECK(std::vector<uint8_t>(mode.begin(), mode.begin() + 10) == std::vector<uint8_t>({0, 0, 0, 0, 0, 0xB4, 0x19, 0, 0, 8}));
    CHECK(std::string(mode.begin() + 18, mode.end()) == "Rev 6.43990408");
    rig.send({0x12, 0, 4, 0, 6});                                  // the time until it stops, and what is behind it
    CHECK(rig.interrupt());
    CHECK_EQ(rig.status() & 0x08, 0x08u);
    CHECK_EQ(rig.in(kReason), 0u);                                 // it wants data
    CHECK_EQ(rig.in(kLow), 6u);
    rig.out(kData, 0x2C01, 2);
    rig.out(kData, 0x0008, 2);
    CHECK(!rig.interrupt());
    rig.out(kData, 0x0300, 2);
    CHECK(rig.interrupt());
    CHECK_EQ(rig.status(), 0x50u);
    mode = ask(rig, {0x11, 0, 4, 0, 6});
    CHECK(mode == std::vector<uint8_t>({0x01, 0x2C, 0x08, 0, 0, 3}));
}

TEST_CASE(contents_and_sessions) {
    DriveRig rig;
    const std::vector<uint8_t> low = ask(rig, {0x14, 0, 0, 1, 0x98}), high = ask(rig, {0x14, 1, 0, 1, 0x98});
    CHECK_EQ(low.size(), 408u);
    CHECK_EQ(high.size(), 408u);
    if (low.size() != 408 || high.size() != 408) return;
    const auto word = [](const std::vector<uint8_t>& t, uint32_t i) { return uint32_t(t[4 * i]) << 24 | uint32_t(t[4 * i + 1]) << 16 | uint32_t(t[4 * i + 2]) << 8 | t[4 * i + 3]; };
    CHECK_EQ(word(low, 0), 0x41000096u);
    CHECK_EQ(word(low, 100), 0x01020000u);
    CHECK_EQ(word(high, 0), 0xFFFFFFFFu);
    CHECK_EQ(word(high, 2), 0x4100B05Eu);
    CHECK_EQ(word(high, 101), 0x410861B4u);
    CHECK(ask(rig, {0x15, 0, 0, 0, 6}) == std::vector<uint8_t>({1, 0, 2, 0x08, 0x61, 0xB4}));
    CHECK(ask(rig, {0x15, 0, 2, 0, 6}) == std::vector<uint8_t>({1, 0, 3, 0x00, 0xB0, 0x5E}));
}

TEST_CASE(sectors_through_the_data_register) {
    DriveRig rig;
    rig.send(read_packet(45150, 2));
    CHECK(!rig.interrupt());
    CHECK_EQ(rig.alternate(), 0x80u);                              // busy
    rig.bus.advance(kSeekTime + 2 * kSectorTime - 1);
    CHECK(!rig.interrupt());
    rig.bus.advance(1);
    CHECK(rig.interrupt());
    CHECK_EQ(rig.in(kReason), 2u);
    std::vector<uint32_t> pieces;
    CHECK(rig.take(&pieces) == sectors_of(rig.disc, 45150, 2));
    CHECK(pieces == std::vector<uint32_t>({4096}));
    CHECK(good(rig));
    CHECK_EQ(rig.in(kSector), 0x81u);

    // More than the drive's memory: in pieces of what it has. What comes next needs no seek.
    pieces.clear();
    const uint64_t before = rig.bus.now();
    rig.send(read_packet(45152, 20));
    CHECK(rig.take(&pieces) == sectors_of(rig.disc, 45152, 20));
    CHECK(pieces == std::vector<uint32_t>({16384, 16384, 8192}));
    CHECK_EQ(rig.bus.now() - before, 20 * kSectorTime);

    // In pieces as large as the program says, also when a sector is larger.
    for (const uint32_t limit : {0x1000u, 0x0200u}) {
        pieces.clear();
        rig.out(kLow, limit & 0xFF);
        rig.out(kHigh, limit >> 8);
        rig.send(read_packet(46060, 4));
        CHECK(rig.take(&pieces) == sectors_of(rig.disc, 46060, 4));
        CHECK_EQ(pieces.size(), 4 * 2048 / limit);
        CHECK(std::all_of(pieces.begin(), pieces.end(), [limit](uint32_t p) { return p == limit; }));
    }
    CHECK(ask(rig, read_packet(45150, 0)).empty());
    CHECK(good(rig));

    // The time of an address in minutes, and all of a sector.
    std::vector<uint8_t> whole(2352);
    rig.disc.read_raw(45151, whole.data());
    CHECK(ask(rig, {0x30, 0xF1, 10, 2, 1, 0, 0, 0, 0, 0, 1}) == whole);
    rig.disc.read_raw(760, whole.data());
    CHECK(ask(rig, {0x30, 0x22, 0, 0x02, 0xF8, 0, 0, 0, 0, 0, 1}) == whole);                    // music, asked for as such
    ask(rig, {0x30, 0x24, 0, 0x02, 0xF8, 0, 0, 0, 0, 0, 1});       // and as data
    CHECK_EQ(error(rig), 0x056400u);
    ask(rig, read_packet(20000, 1));
    CHECK_EQ(error(rig), 0x052100u);
    CHECK(ask(rig, {0x31, 0x20, 0, 0xB0, 0x5E, 0, 0, 3, 0, 0xB0, 0x61}) == sectors_of(rig.disc, 45150, 3));
}

TEST_CASE(a_sector_that_cannot_be_read) {
    DriveRig rig;
    rig.disc.scratched.insert(45152);
    CHECK(ask(rig, read_packet(45150, 4)) == sectors_of(rig.disc, 45150, 2));
    CHECK_EQ(rig.alternate(), 0x51u);
    CHECK_EQ(rig.in(kError), 0x30u);
    CHECK_EQ(error(rig), 0x031100u);

    rig.send(read_packet(45160, 8));                               // and the lid opens
    rig.bus.advance(1000);
    rig.drive.open_lid();
    CHECK(rig.take().empty());
    CHECK_EQ(rig.alternate(), 0x51u);
    CHECK_EQ(error(rig), 0x023A00u);
}

TEST_CASE(sectors_by_transfer) {
    DriveRig rig;
    system::Holly holly(rig.bus, one_cycle_a_byte());
    rig.bus.part = &holly;
    holly.set_gd(&rig.drive);
    const auto set = [&](uint32_t low, uint32_t v) { holly.write(0x005F0000u | low, v, 4); };
    const auto transfer = [&](uint32_t address, uint32_t bytes) {
        set(0x7404, address);
        set(0x7408, bytes);
        set(0x740C, 1);
        set(0x7414, 1);
        set(0x7418, 1);
    };
    const auto memory = [&](uint32_t address, uint32_t bytes) {
        std::vector<uint8_t> m(bytes);
        rig.bus.read_block(address, m.data(), bytes);
        return m;
    };
    rig.out(kFeatures, 1);
    rig.send(read_packet(45150, 16));
    transfer(kMemory + 0x10000, 16 * 2048);
    CHECK_EQ(rig.alternate(), 0x80u);
    const uint64_t disc = kSeekTime + 16 * kSectorTime;
    rig.bus.advance(disc);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 0u);                       // the disc has only just given the last one
    CHECK(!rig.interrupt());                                       // and nobody was bothered in between
    rig.bus.advance(2 * 16384);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 1u);
    CHECK(rig.interrupt());
    CHECK(memory(kMemory + 0x10000, 16 * 2048) == sectors_of(rig.disc, 45150, 16));
    CHECK_EQ(rig.status(), 0x50u);
    CHECK_EQ(rig.in(kReason), 3u);

    // One command, two transfers; the sectors were read in the meantime.
    rig.bus.advance(100 * kSectorTime);
    rig.send(read_packet(45166, 3));
    transfer(kMemory + 0x20000, 2048);
    rig.bus.advance(2048 + 1);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 2u);
    CHECK(!rig.interrupt());
    transfer(kMemory + 0x20800, 4096);
    rig.bus.advance(4096 + 1);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 3u);
    CHECK(rig.interrupt());
    CHECK(memory(kMemory + 0x20000, 6144) == sectors_of(rig.disc, 45166, 3));
    CHECK_EQ(rig.status(), 0x50u);

    // A bad one in the middle: Holly goes on waiting, and the program hears it from the drive.
    rig.disc.scratched.insert(45170);
    rig.send(read_packet(45169, 2));
    transfer(kMemory + 0x30000, 4096);
    rig.bus.advance(100 * kSectorTime);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 3u);
    CHECK_EQ(rig.status(), 0x51u);
    CHECK(memory(kMemory + 0x30000, 2048) == sectors_of(rig.disc, 45169, 1));
    CHECK_EQ(error(rig), 0x031100u);
}

TEST_CASE(music_by_packets) {
    DriveRig rig;
    ask(rig, {0x20, 2, 0, 10, 0, 0, 0, 0, 0, 13, 25});             // minutes, seconds, frames: 750 to 1000
    CHECK(good(rig));
    rig.bus.advance(music(100));
    CHECK_EQ(rig.unit.fad(), 850u);
    CHECK_EQ(rig.in(kSector), 0x83u);
    ask(rig, {0x21, 4});
    CHECK_EQ(rig.in(kSector), 0x81u);
    ask(rig, {0x20, 7});                                           // go on
    rig.bus.advance(music(1));
    CHECK_EQ(rig.unit.fad(), 851u);
    ask(rig, {0x22, 0, 1, 4});                                     // back, four times as fast
    CHECK_EQ(rig.in(kSector), 0x85u);
    rig.bus.advance(music(10));
    CHECK_EQ(rig.unit.fad(), 811u);
    ask(rig, {0x21, 1, 0, 0xB2, 0x52});
    CHECK_EQ(rig.unit.fad(), 45650u);
    ask(rig, {0x21, 2, 0, 10, 5});
    CHECK_EQ(rig.unit.fad(), 755u);
    ask(rig, {0x21, 3});
    CHECK_EQ(rig.in(kSector), 0x82u);
    ask(rig, {0x20, 1, 0, 0x02, 0xEE, 0, 15});                     // to the end of the area
    rig.bus.advance(kSpinUpTime + music(249));
    CHECK_EQ(rig.unit.fad(), 999u);
    rig.bus.advance(music(2));
    CHECK_EQ(rig.unit.fad(), 751u);
    ask(rig, {0x20, 1, 0, 0xB0, 0x5E, 0, 0, 0, 0, 0xB0, 0x80});    // no music there
    CHECK_EQ(error(rig), 0x056400u);
    ask(rig, {0x20, 3});
    CHECK_EQ(error(rig), 0x052400u);

    const std::vector<uint8_t> q = ask(rig, {0x40, 1, 0, 0, 14});
    CHECK_EQ(q.size(), 14u);
    CHECK(q.size() == 14 && q[1] == 0x11 && q[5] == 2);
    CHECK_EQ(ask(rig, {0x40, 0, 0, 0, 100}).size(), 100u);
    CHECK_EQ(ask(rig, {0x40, 0, 0, 0, 4}).size(), 4u);
    rig.send(read_packet(45150, 1));                               // reading ends it
    CHECK_EQ(rig.unit.audio_code(), 0x15u);
}

TEST_CASE(checking_the_disc) {
    DriveRig rig;
    CHECK(ask(rig, {0x70, 0x1F}).empty());
    CHECK(good(rig));
    const std::vector<uint8_t> values = system::gdrom::spread_values(ask(rig, {0x71, 0x1F}), 43);
    CHECK(values.size() == 43 && values[0] == 0x1F);
    ask(rig, {0x72, 0});
    CHECK(system::gdrom::spread_values(ask(rig, {0x73}), 14) == std::vector<uint8_t>({0x00, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x20, 0x21, 0x22, 0x30, 0x31, 0x40}));
    unsigned asked = 0;
    rig.drive.on_open_request([&] { ++asked; });
    ask(rig, {0x16});
    CHECK(good(rig));
    CHECK_EQ(asked, 1u);
}

TEST_CASE(resets) {
    DriveRig rig;
    rig.send(read_packet(45150, 8));
    rig.out(kStatus, 0x08);                                        // whatever it does
    CHECK_EQ(rig.in(kHigh) << 8 | rig.in(kLow), 0xEB14u);
    rig.bus.advance(100 * kSectorTime);
    CHECK_EQ(rig.bus.count(kGdRom), 0u);
    CHECK(ask(rig, read_packet(45150, 1)) == sectors_of(rig.disc, 45150, 1));

    ask(rig, {0x20, 1, 0, 0x02, 0xEE, 0, 15});
    rig.out(kControl, 0x04);
    rig.out(kControl, 0x00);
    CHECK_EQ(rig.status(), 0x50u);
    CHECK_EQ(rig.unit.audio_code(), 0x11u);                        // the registers only
    rig.drive.reset();                                             // the whole console
    CHECK_EQ(rig.unit.audio_code(), 0x15u);

    const unsigned raised = rig.bus.count(kGdRom);
    rig.out(kControl, 0x02);                                       // no interrupts: a program that looks
    rig.send({0x00});
    CHECK_EQ(rig.alternate(), 0x50u);
    CHECK_EQ(rig.bus.count(kGdRom), raised);
    rig.out(kControl, 0x00);

    LogOfHolly log;
    CHECK_EQ(rig.in(0x00), 0u);
    rig.out(0x04, 1);
    rig.in(0x08);
    CHECK_EQ(log.with("disc drive"), 2u);
    CHECK_EQ(rig.in(kData, 2), 0xFFFFu);                           // nothing to give
    std::vector<uint8_t> nothing(16, 0x77);
    CHECK_EQ(rig.drive.dma_read(nothing.data(), 16), 0u);
}

TEST_MAIN_BEGIN
    RUN(who_it_is);
    RUN(what_is_wrong);
    RUN(state_and_mode);
    RUN(contents_and_sessions);
    RUN(sectors_through_the_data_register);
    RUN(a_sector_that_cannot_be_read);
    RUN(sectors_by_transfer);
    RUN(music_by_packets);
    RUN(checking_the_disc);
    RUN(resets);
TEST_MAIN_END
