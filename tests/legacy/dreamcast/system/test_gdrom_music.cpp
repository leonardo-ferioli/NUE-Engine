// Music: where it is by the clock, what the sound chip gets, and what a program reads about it. 75 sectors a second and 588 samples in each are the disc's own numbers (IEC 60908), so every place is counted by hand;
// the check value of a time is computed by the test the way a player does it, over the whole of the twelve bytes.
#include "gdrom_support.hpp"
#include "nue_test.h"

#include "gdrom/subcode.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using namespace nue::legacy::dreamcast::system::gdrom;
using nue::legacy::dreamcast::system::GdDriveState;

namespace {

struct Heard {
    std::vector<int16_t> samples;
    Heard(DriveRig& rig, uint32_t frames) : samples(2 * frames, 0x5555) { rig.drive.cd_samples(samples.data(), frames); }
    bool from(uint32_t fad, uint32_t sample) const {
        for (size_t i = 0; i < samples.size() / 2; ++i) {
            const uint32_t at = sample + uint32_t(i);
            if (samples[2 * i] != left_sample(fad + at / 588, at % 588) || samples[2 * i + 1] != right_sample(fad + at / 588, at % 588)) return false;
        }
        return true;
    }
    bool silent() const { return std::all_of(samples.begin(), samples.end(), [](int16_t s) { return s == 0; }); }
};

}  // namespace

TEST_CASE(where_it_is_by_the_clock) {
    DriveRig rig;
    CHECK(rig.unit.play_tracks(2, 2, 0).good());                   // 750 to 999
    CHECK(rig.drive.status().state == GdDriveState::playing);
    CHECK_EQ(rig.unit.audio_code(), 0x11u);
    CHECK_EQ(rig.unit.fad(), 750u);
    rig.bus.advance(music(10) - 1);
    CHECK_EQ(rig.unit.fad(), 759u);
    rig.bus.advance(1);
    CHECK_EQ(rig.unit.fad(), 760u);
    CHECK_EQ(rig.drive.status().track, 2u);

    rig.unit.pause();
    CHECK_EQ(rig.unit.audio_code(), 0x12u);
    CHECK(rig.drive.status().state == GdDriveState::paused);
    rig.bus.advance(kClock * 5);
    CHECK_EQ(rig.unit.fad(), 760u);
    rig.unit.go_on();
    rig.bus.advance(music(239));
    CHECK_EQ(rig.unit.fad(), 999u);
    CHECK_EQ(rig.unit.audio_code(), 0x11u);
    rig.bus.advance(music(1) + 1);
    CHECK_EQ(rig.unit.audio_code(), 0x13u);                        // it has ended, and says so
    CHECK_EQ(rig.unit.fad(), 999u);
    CHECK(rig.drive.status().state == GdDriveState::paused);
    rig.unit.go_on();                                              // nothing to go on with
    CHECK_EQ(rig.unit.audio_code(), 0x13u);
}

TEST_CASE(again_and_again) {
    DriveRig rig;
    CHECK(rig.unit.play(45650, 45660, 2).good());                  // ten sectors, three times
    CHECK_EQ(rig.drive.status().repeats, 2u);
    rig.bus.advance(music(9));
    CHECK_EQ(rig.unit.fad(), 45659u);
    rig.bus.advance(music(3));
    CHECK_EQ(rig.unit.fad(), 45652u);
    CHECK_EQ(rig.drive.status().repeats, 1u);
    rig.bus.advance(music(17));
    CHECK_EQ(rig.unit.fad(), 45659u);
    CHECK_EQ(rig.drive.status().repeats, 0u);
    rig.bus.advance(music(1));
    CHECK_EQ(rig.unit.audio_code(), 0x13u);

    CHECK(rig.unit.play(45650, 45660, 15).good());
    rig.bus.advance(music(10007));
    CHECK_EQ(rig.unit.audio_code(), 0x11u);
    CHECK_EQ(rig.unit.fad(), 45657u);
    CHECK_EQ(rig.drive.status().repeats, 15u);
}

TEST_CASE(what_cannot_be_played) {
    DriveRig rig;
    CHECK(rig.unit.play_tracks(4, 5, 0).good());                   // two that lie together
    rig.bus.advance(music(150));
    CHECK_EQ(rig.unit.fad(), 45800u);
    CHECK_EQ(rig.drive.status().track, 5u);
    // None of these stops what plays.
    CHECK(rig.unit.play_tracks(3, 3, 0) == sense::kOtherKind);
    CHECK(rig.unit.play_tracks(4, 6, 0) == sense::kOtherKind);
    CHECK(rig.unit.play_tracks(5, 4, 0) == sense::kBadField);
    CHECK(rig.unit.play_tracks(7, 7, 0) == sense::kBeyond);
    CHECK(rig.unit.play(45200, 45300, 0) == sense::kOtherKind);
    CHECK(rig.unit.play(750, 750, 0) == sense::kBeyond);
    CHECK(rig.unit.play(1000, 1010, 0) == sense::kBeyond);
    CHECK_EQ(rig.unit.fad(), 45800u);
    CHECK_EQ(rig.unit.audio_code(), 0x11u);
    rig.drive.set_disc(nullptr);
    CHECK(rig.unit.play(750, 760, 0) == sense::kNoDisc);
    CHECK_EQ(rig.unit.audio_code(), 0x15u);
}

TEST_CASE(what_the_sound_chip_gets) {
    DriveRig rig;
    CHECK(Heard(rig, 100).silent());
    CHECK(rig.unit.play_tracks(2, 2, 0).good());
    CHECK(Heard(rig, 90).from(750, 0));                            // before their time, but not by much: one after the other
    constexpr uint64_t kHundred = kClock / 441 + 1;                // time for 100
    rig.bus.advance(kHundred);
    CHECK(Heard(rig, 100).from(750, 90));
    CHECK(Heard(rig, 90).from(750, 190));
    CHECK(Heard(rig, 700).from(750, 100));                         // it asked for more than there can have been: back to the clock
    rig.bus.advance(music(20) - kHundred);
    CHECK(Heard(rig, 1000).from(770, 0));                          // and forward, over the border of two sectors
    rig.unit.pause();
    CHECK(Heard(rig, 10).silent());
    rig.unit.go_on();
    CHECK(!Heard(rig, 10).silent());

    // A sector that cannot be read is silent, and so is data. Time goes on over them.
    rig.disc.scratched.insert(45655);
    CHECK(rig.unit.play(45655, 45657, 0).good());
    Heard both(rig, 588 + 10);
    CHECK(std::all_of(both.samples.begin(), both.samples.begin() + 2 * 588, [](int16_t s) { return s == 0; }));
    CHECK_EQ(both.samples[2 * 588], left_sample(45656, 0));
    CHECK_EQ(both.samples[2 * 590 + 1], right_sample(45656, 2));

    // The end, with a repeat before it.
    CHECK(rig.unit.play(45650, 45651, 1).good());
    const Heard all(rig, 588 * 3);
    CHECK_EQ(all.samples[2 * 587], left_sample(45650, 587));
    CHECK_EQ(all.samples[2 * 588], left_sample(45650, 0));
    CHECK(std::all_of(all.samples.begin() + 2 * 588 * 2, all.samples.end(), [](int16_t s) { return s == 0; }));
}

TEST_CASE(the_same_without_the_files) {
    DriveRig rig;
    CHECK(rig.unit.play_tracks(2, 2, 0).good());
    for (uint32_t fad = 750; fad < 1000; ++fad) rig.disc.scratched.insert(fad);
    rig.bus.advance(music(33));
    CHECK(Heard(rig, 50).silent());
    CHECK_EQ(rig.unit.fad(), 783u);
}

TEST_CASE(seeking_and_scanning) {
    DriveRig rig;
    CHECK(rig.unit.play(750, 900, 0).good());
    rig.bus.advance(music(20));
    CHECK(rig.unit.seek(800).good());                              // inside of what is played: paused there
    CHECK_EQ(rig.unit.audio_code(), 0x12u);
    CHECK_EQ(rig.unit.fad(), 800u);
    rig.unit.go_on();
    rig.bus.advance(music(5));
    CHECK_EQ(rig.unit.fad(), 805u);
    CHECK(Heard(rig, 20).from(805, 0));

    CHECK(rig.unit.scan(false, 0).good());                         // eight times as fast
    CHECK(rig.drive.status().state == GdDriveState::scanning);
    CHECK(Heard(rig, 20).silent());
    rig.bus.advance(music(5));
    CHECK_EQ(rig.unit.fad(), 845u);
    rig.unit.go_on();                                              // the music from there
    CHECK_EQ(rig.unit.audio_code(), 0x11u);
    rig.bus.advance(music(2));
    CHECK_EQ(rig.unit.fad(), 847u);
    CHECK(rig.unit.scan(false, 2).good());
    rig.bus.advance(music(100));
    CHECK_EQ(rig.unit.fad(), 899u);                                // not beyond what is played
    CHECK_EQ(rig.unit.audio_code(), 0x12u);
    CHECK(rig.unit.scan(true, 0).good());
    rig.bus.advance(music(4));
    CHECK_EQ(rig.unit.fad(), 867u);
    rig.unit.pause();
    CHECK_EQ(rig.unit.fad(), 867u);
    CHECK(rig.unit.scan(true, 0).good());
    rig.bus.advance(music(500));
    CHECK_EQ(rig.unit.fad(), 750u);

    CHECK(rig.unit.seek(45200).good());                            // away from the music: nothing is known about it any more
    CHECK_EQ(rig.unit.audio_code(), 0x15u);
    CHECK_EQ(rig.unit.fad(), 45200u);
    CHECK(rig.unit.seek(2000) == sense::kBeyond);
    rig.unit.stop();
    CHECK(rig.drive.status().state == GdDriveState::standby);
    CHECK_EQ(rig.unit.fad(), 150u);
    CHECK(rig.unit.play(750, 900, 0).good());                      // it has to turn first
    CHECK(rig.drive.status().state == GdDriveState::busy);
    rig.bus.advance(kSpinUpTime + music(3));
    CHECK_EQ(rig.unit.fad(), 753u);
}

TEST_CASE(the_lid) {
    DriveRig rig;
    TestDisc second = music_cd();
    CHECK(rig.unit.check().good());                                // it was there from the start
    CHECK(rig.unit.play_tracks(2, 2, 15).good());
    rig.drive.open_lid();
    CHECK(rig.drive.status().state == GdDriveState::open);
    CHECK(rig.drive.disc() == nullptr);
    CHECK_EQ(rig.unit.audio_code(), 0x15u);
    CHECK(rig.unit.check() == sense::kNoDisc);
    CHECK(rig.unit.check() == sense::kNoDisc);
    rig.drive.close_lid(nullptr);
    CHECK(rig.drive.status().state == GdDriveState::empty);
    CHECK(rig.unit.check() == sense::kNoDisc);
    rig.drive.open_lid();
    rig.drive.close_lid(&second);
    CHECK(rig.drive.status().state == GdDriveState::busy);
    CHECK(rig.unit.check() == sense::kChanged);                    // once
    CHECK(rig.unit.check().good());
    rig.bus.advance(kSpinUpTime);
    CHECK(rig.drive.status().state == GdDriveState::paused);
    CHECK_EQ(rig.drive.status().type, 0x00u);
}

TEST_CASE(between_the_samples) {
    DriveRig rig;
    uint8_t out[kSubcodeBytes];
    CHECK_EQ(subcode(rig.unit, 1, out), 14u);
    CHECK_EQ(out[1], 0x15u);
    CHECK(rig.unit.play_tracks(2, 2, 0).good());
    rig.bus.advance(music(160));                                   // 910: 12 seconds and 10 frames on the disc, 2 and 10 in the track
    CHECK_EQ(subcode(rig.unit, 1, out), 14u);
    const uint8_t time[14] = {0, 0x11, 0, 14, 0x01, 2, 1, 0, 0, 160, 0, 0, 3, 0x8E};
    CHECK(std::memcmp(out, time, 14) == 0);

    CHECK_EQ(subcode(rig.unit, 0, out), 100u);
    CHECK_EQ(out[3], 100u);
    uint8_t q[12] = {};
    for (unsigned i = 0; i < 96; ++i) {
        CHECK((out[4 + i] & ~0x40) == 0);
        q[i / 8] = uint8_t(q[i / 8] | (out[4 + i] ? 0x80 >> i % 8 : 0));
    }
    const uint8_t channel[10] = {0x01, 0x02, 1, 0x00, 0x02, 0x10, 0, 0x00, 0x12, 0x10};
    CHECK(std::memcmp(q, channel, 10) == 0);
    // With the check value put back as it was before it was turned over, the rest of the division over all twelve bytes is nothing.
    unsigned rest = 0;
    q[10] = uint8_t(~q[10]);
    q[11] = uint8_t(~q[11]);
    for (const uint8_t byte : q) for (int bit = 7; bit >= 0; --bit) rest = (rest << 1 ^ ((rest >> 15 ^ byte >> bit) & 1 ? 0x1021u : 0u)) & 0xFFFF;
    CHECK_EQ(rest, 0u);

    CHECK_EQ(subcode(rig.unit, 2, out), 24u);
    CHECK_EQ(out[4], 2u);
    CHECK_EQ(out[8], 0u);                                          // there is no such number
    CHECK_EQ(subcode(rig.unit, 3, out), 24u);
    CHECK_EQ(out[4], 3u);
    CHECK_EQ(out[6], 2u);
    CHECK_EQ(subcode(rig.unit, 4, out), 0u);
}

TEST_MAIN_BEGIN
    RUN(where_it_is_by_the_clock);
    RUN(again_and_again);
    RUN(what_cannot_be_played);
    RUN(what_the_sound_chip_gets);
    RUN(the_same_without_the_files);
    RUN(seeking_and_scanning);
    RUN(the_lid);
    RUN(between_the_samples);
TEST_MAIN_END
