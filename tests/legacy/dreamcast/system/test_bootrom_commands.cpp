// Every command of the disc services that is over at once: contents, music, state, settings, subcode, and what the drive says of itself. The places on the disc are those of gdrom_disc.hpp.
#include "bootrom_support.hpp"
#include "nue_test.h"

#include "gdrom/layout.hpp"
#include "gdrom/subcode.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using namespace nue::legacy::dreamcast::system::bootrom;
using nue::legacy::dreamcast::system::GdDriveState;

namespace {

// Word `i` of a table of contents: tracks 1 to 99, the first one, the last one, the end.
bool contents_are(ServiceRig& rig, const std::vector<std::pair<uint32_t, uint32_t>>& expected) {
    for (uint32_t i = 0; i < 102; ++i) {
        uint32_t value = 0xFFFFFFFF;
        for (const auto& e : expected) if (e.first == i) value = e.second;
        if (rig.word(kBufferInside + 4 * i) != value) return false;
    }
    return rig.words[2] == 408 && rig.untouched(kBufferInside + 408, 16);
}

uint32_t state_of(ServiceRig& rig, uint32_t* type = nullptr) {
    uint32_t words[2] = {99, 99};
    CHECK_EQ(rig.services.drive_status(words), 0);
    if (type) *type = words[1];
    return words[0];
}

}  // namespace

TEST_CASE(contents) {
    ServiceRig rig;
    const std::vector<std::pair<uint32_t, uint32_t>> first = {{0, 0x41000096}, {1, 0x010002EE}, {99, 0x41010000}, {100, 0x01020000}, {101, 0x010003E8}};
    CHECK_EQ(rig.run(kToc, {0, kBuffer}), kDone);
    CHECK(contents_are(rig, first));
    CHECK_EQ(rig.run(kToc2, {1, kBuffer}), kDone);
    CHECK(contents_are(rig, {{2, 0x4100B05E}, {3, 0x0100B252}, {4, 0x0100B2E8}, {5, 0x4100B3E2}, {99, 0x41030000}, {100, 0x41060000}, {101, 0x410861B4}}));
    CHECK(rig.failed(kToc, {2, kBuffer}, 5, 0x24));
}

TEST_CASE(a_cd_that_calls_itself_a_gd_rom) {
    // It was made from one, and its description says so: the drive calls it a GD-ROM, and the second area is its last session.
    ServiceRig rig(written_cd());
    uint32_t type = 0;
    state_of(rig, &type);
    CHECK_EQ(type, 0x80u);
    CHECK_EQ(rig.run(kToc2, {1, kBuffer}), kDone);
    CHECK(contents_are(rig, {{1, 0x41002E4C}, {99, 0x41020000}, {100, 0x41020000}, {101, 0x41003040}}));

    // One that says nothing of the kind is a CD, whose second area is empty.
    TestDisc plain = written_cd();
    plain.about = std::string(80, 'x');
    rig.drive.set_disc(&plain);
    state_of(rig, &type);
    CHECK_EQ(type, 0x20u);
    CHECK_EQ(rig.run(kToc2, {1, kBuffer}), kDone);
    CHECK(contents_are(rig, {}));
    TestDisc music = music_cd();
    rig.drive.set_disc(&music);
    state_of(rig, &type);
    CHECK_EQ(type, 0u);

    system::BootRomSettings how;
    how.gd_rom_by_description = false;
    ServiceRig strict(written_cd(), round_times(), how);
    state_of(strict, &type);
    CHECK_EQ(type, 0x20u);
    CHECK_EQ(strict.run(kToc2, {1, kBuffer}), kDone);
    CHECK(contents_are(strict, {}));
}

TEST_CASE(music_by_tracks) {
    ServiceRig rig;
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::paused));
    CHECK_EQ(rig.run(kPlayTracks, {4, 5, 0xFFFFFFFF}), kDone);     // for ever
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::playing));
    rig.bus.advance(music(160));

    const std::array<uint32_t, 4> where = {kBuffer, kBuffer + 4, kBuffer + 8, kBuffer + 12};
    CHECK_EQ(rig.run(kStatus, where), kDone);
    CHECK_EQ(rig.words[2], 10u);
    CHECK_EQ(rig.word(kBufferInside), 0x00000F03u);                // playing, 15 times more
    CHECK_EQ(rig.word(kBufferInside + 4), 5u);
    CHECK_EQ(rig.word(kBufferInside + 8), 0x10000000u + 45810);
    CHECK_EQ(rig.word(kBufferInside + 12), 1u);

    CHECK_EQ(rig.run(kPause), kDone);
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::paused));
    rig.bus.advance(kClock);
    CHECK_EQ(rig.unit.fad(), 45810u);
    CHECK_EQ(rig.run(kRelease), kDone);
    rig.bus.advance(music(5));
    CHECK_EQ(rig.unit.fad(), 45815u);
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::playing));

    CHECK_EQ(rig.run(kSeek, {45700}), kDone);                      // and stays there
    rig.bus.advance(kClock);
    CHECK_EQ(rig.unit.fad(), 45700u);
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::paused));
    CHECK_EQ(rig.run(kRelease), kDone);
    rig.bus.advance(music(1));
    CHECK_EQ(rig.unit.fad(), 45701u);

    CHECK_EQ(rig.run(kStop), kDone);
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::standby));
    CHECK_EQ(rig.run(kStatus, where), kDone);
    CHECK_EQ(rig.word(kBufferInside), uint32_t(GdDriveState::standby));
}

TEST_CASE(music_by_sectors) {
    ServiceRig rig;
    CHECK_EQ(rig.run(kPlaySectors, {760, 770, 1}), kDone);
    rig.bus.advance(music(12));
    CHECK_EQ(rig.unit.fad(), 762u);                                // for the second time
    CHECK_EQ(rig.run(kStatus, {kBuffer, 0, 0, 0}), kDone);         // the program wants to know only the first
    CHECK_EQ(rig.word(kBufferInside), 3u);
    CHECK(rig.untouched(kBufferInside + 4, 12));
    rig.bus.advance(music(20));
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::paused));

    CHECK(rig.failed(kPlaySectors, {200, 300, 0}, 5, 0x64));       // data
    CHECK(rig.failed(kPlaySectors, {800, 800, 0}, 5, 0x21));
    CHECK(rig.failed(kPlayTracks, {1, 2, 0}, 5, 0x64));
    CHECK(rig.failed(kPlayTracks, {7, 7, 0}, 5, 0x21));
    CHECK(rig.failed(kPlayTracks, {5, 4, 0}, 5, 0x24));
    CHECK(rig.failed(kSeek, {600000}, 5, 0x21));

    // In data the control bits of the track say so.
    CHECK_EQ(rig.run(kSeek, {45200}), kDone);
    CHECK_EQ(rig.run(kStatus, {0, 0, kBuffer, 0}), kDone);
    CHECK_EQ(rig.word(kBufferInside), 0x14000000u + 45200);
}

TEST_CASE(a_scan) {
    ServiceRig rig;
    CHECK_EQ(rig.run(kPlayTracks, {4, 4, 0}), kDone);
    CHECK_EQ(rig.run(kScan, {0, 0}), kDone);                       // forwards, as fast as the drive does it: eight times
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::scanning));
    rig.bus.advance(music(10));
    CHECK_EQ(rig.unit.fad(), 45730u);
    CHECK_EQ(rig.run(kScan, {1, 4}), kDone);
    rig.bus.advance(music(10));
    CHECK_EQ(rig.unit.fad(), 45690u);
    CHECK_EQ(rig.run(kRelease), kDone);
    CHECK_EQ(state_of(rig), uint32_t(GdDriveState::playing));
    CHECK_EQ(rig.unit.fad(), 45690u);
}

TEST_CASE(what_the_drive_was_told) {
    ServiceRig rig;
    CHECK_EQ(rig.run(kGetMode, {kBuffer}), kDone);
    CHECK_EQ(rig.words[2], 10u);
    const uint32_t usual[4] = {0, 180, 0x19, 8};
    for (uint32_t i = 0; i < 4; ++i) CHECK_EQ(rig.word(kBufferInside + 4 * i), usual[i]);
    CHECK_EQ(rig.run(kSetMode, {1, 600, 3, 2}), kDone);
    CHECK_EQ(rig.run(kGetMode, {kBuffer}), kDone);
    const uint32_t other[4] = {1, 600, 3, 2};
    for (uint32_t i = 0; i < 4; ++i) CHECK_EQ(rig.word(kBufferInside + 4 * i), other[i]);
    CHECK_EQ(rig.run(kInit), kDone);
    CHECK_EQ(rig.run(kGetMode, {kBuffer}), kDone);
    for (uint32_t i = 0; i < 4; ++i) CHECK_EQ(rig.word(kBufferInside + 4 * i), usual[i]);
}

TEST_CASE(between_the_samples) {
    ServiceRig rig;
    CHECK_EQ(rig.run(kPlayTracks, {2, 2, 0}), kDone);
    rig.bus.advance(music(80));
    uint8_t expected[system::gdrom::kSubcodeBytes];
    CHECK_EQ(system::gdrom::subcode(rig.unit, 1, expected), 14u);
    CHECK_EQ(rig.run(kSubcode, {1, 14, kBuffer}), kDone);
    CHECK_EQ(rig.words[2], 14u);
    CHECK(rig.memory(kBufferInside, 14) == std::vector<uint8_t>(expected, expected + 14));
    CHECK(rig.untouched(kBufferInside + 14, 4));
    CHECK_EQ(expected[1], 0x11u);                                  // it plays
    CHECK_EQ(expected[5], 2u);                                     // track 2
    CHECK_EQ(uint32_t(expected[11]) << 16 | uint32_t(expected[12]) << 8 | expected[13], 830u);

    CHECK_EQ(rig.run(kSubcode, {1, 4, kBuffer + 0x100}), kDone);   // only the beginning
    CHECK_EQ(rig.words[2], 4u);
    CHECK(rig.untouched(kBufferInside + 0x104, 16));
    CHECK_EQ(rig.run(kSubcode, {0, 1000, kBuffer + 0x200}), kDone);
    CHECK_EQ(rig.words[2], 100u);
    CHECK(rig.failed(kSubcode, {4, 100, kBuffer}, 5, 0x24));
}

TEST_CASE(sessions) {
    ServiceRig rig;
    CHECK_EQ(rig.run(kSession, {0, kBuffer}), kDone);
    CHECK_EQ(rig.words[2], 6u);
    CHECK(rig.memory(kBufferInside, 6) == std::vector<uint8_t>({1, 0, 2, 0x08, 0x61, 0xB4}));  // two of them, and the end: 549300
    CHECK_EQ(rig.run(kSession, {2, kBuffer}), kDone);
    CHECK(rig.memory(kBufferInside, 6) == std::vector<uint8_t>({1, 0, 3, 0x00, 0xB0, 0x5E}));  // from track 3 on, at 45150
    CHECK(rig.failed(kSession, {100, kBuffer}, 5, 0x24));
}

TEST_CASE(small_ones) {
    ServiceRig rig;
    CHECK_EQ(rig.run(kVersion, {kBuffer}), kDone);
    CHECK_EQ(rig.words[2], 28u);
    const std::vector<uint8_t> text = rig.memory(kBufferInside, 28);
    CHECK(std::string(text.begin(), text.end()) == "GDC Version 1.10 1999-03-31\x02");
    CHECK(rig.untouched(kBufferInside + 28, 4));

    int asked = 0;
    rig.drive.on_open_request([&asked] { ++asked; });
    CHECK_EQ(rig.run(kOpenLid), kDone);
    CHECK_EQ(asked, 1);
    for (uint32_t command : {kCheckLicence, kNop, kAbortDma}) CHECK_EQ(rig.run(command), kDone);

    rig.drive.open_lid();
    uint32_t type = 1;
    CHECK_EQ(state_of(rig, &type), 6u);
    CHECK_EQ(type, 0u);
    rig.drive.close_lid(nullptr);
    CHECK_EQ(state_of(rig, &type), 7u);
    CHECK_EQ(type, 0u);
    rig.drive.close_lid(&rig.disc);
    CHECK_EQ(state_of(rig, &type), 0u);                            // it gets up to speed
    CHECK_EQ(type, 0x80u);
}

TEST_CASE(how_many_words_they_have) {
    const struct { uint32_t command; unsigned words; } all[] = {
        {kCheckLicence, 0}, {kReadPio, 4}, {kReadDma, 4}, {kToc, 2}, {kToc2, 2}, {kPlayTracks, 3}, {kPlaySectors, 3}, {kPause, 0}, {kRelease, 0}, {kInit, 0}, {kAbortDma, 0}, {kOpenLid, 0}, {kSeek, 1}, {kStreamDma, 2}, {kNop, 0},
        {kGetMode, 1}, {kSetMode, 4}, {kScan, 2}, {kStop, 0}, {kSubcode, 3}, {kSession, 2}, {kStatus, 4}, {kStreamPio, 2}, {kStreamDmaEx, 2}, {kStreamPioEx, 2}, {kVersion, 1}, {47, 0},
    };
    for (const auto& c : all) CHECK_EQ(DiscServices::parameters_of(c.command), c.words);
}

TEST_MAIN_BEGIN
    RUN(contents);
    RUN(a_cd_that_calls_itself_a_gd_rom);
    RUN(music_by_tracks);
    RUN(music_by_sectors);
    RUN(a_scan);
    RUN(what_the_drive_was_told);
    RUN(between_the_samples);
    RUN(sessions);
    RUN(small_ones);
    RUN(how_many_words_they_have);
TEST_MAIN_END
