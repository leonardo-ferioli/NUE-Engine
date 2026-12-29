// Discs for the tests of the drive and of the boot ROM. What a sector holds says which one it is, so a test can compute what has to arrive.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/dreamcast/system/gdrom.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::dreamcast::test {

// Byte `i` of the data in a sector.
inline uint8_t data_byte(uint32_t fad, uint32_t i) { return uint8_t(fad * 13 + (fad >> 8) * 7 + i * 5 + (i >> 8) * 3 + 1); }
// Sample `i` of a sector of music: both sides count, one up and one down.
inline int16_t left_sample(uint32_t fad, uint32_t i) { return int16_t((fad * 588 + i) & 0x7FFF); }
inline int16_t right_sample(uint32_t fad, uint32_t i) { return int16_t(-int((fad * 588 + i) & 0x7FFF)); }

class TestDisc final : public GdDisc {
public:
    TestDisc(Kind kind, std::vector<GdTrack> tracks, uint32_t boot, uint32_t low_end, uint32_t high_end) : kind_(kind), tracks_(std::move(tracks)), boot_(boot), low_end_(low_end), high_end_(high_end) {}

    std::set<uint32_t> scratched;                                  // sectors that cannot be read
    std::vector<uint32_t> asked;                                   // every sector that was read, in order
    uint8_t mode = 1;                                              // of the sectors with data
    bool second_form = false;                                      // of mode 2
    std::string about = "NUE TEST CONSOLENUE TEST MAKER  0000 GD-ROM1/1  JUE     0000000 T-0000N   V1.000";        // the first 0x50 bytes of the boot area

    Kind kind() const override { return kind_; }
    const std::vector<GdTrack>& tracks() const override { return tracks_; }
    uint32_t lead_out(bool high_density) const override { return high_density ? high_end_ : low_end_; }
    uint32_t boot_area() const override { return boot_; }

    bool read_data(uint32_t fad, uint8_t out[2048]) override {
        const GdTrack* t = track(fad);
        if (!t || !(t->control & 4)) return false;
        asked.push_back(fad);
        if (scratched.count(fad)) return false;
        for (uint32_t i = 0; i < 2048; ++i) out[i] = expected(fad, i);
        return true;
    }
    bool read_raw(uint32_t fad, uint8_t out[2352]) override {
        const GdTrack* t = track(fad);
        if (!t) return false;
        asked.push_back(fad);
        if (scratched.count(fad)) return false;
        if (!(t->control & 4)) {
            for (uint32_t i = 0; i < 588; ++i) {
                const uint16_t l = uint16_t(left_sample(fad, i)), r = uint16_t(right_sample(fad, i));
                out[4 * i] = uint8_t(l); out[4 * i + 1] = uint8_t(l >> 8); out[4 * i + 2] = uint8_t(r); out[4 * i + 3] = uint8_t(r >> 8);
            }
            return true;
        }
        for (uint32_t i = 0; i < 2352; ++i) out[i] = uint8_t(0x80 + i % 97);                    // whatever checks and corrects it
        out[15] = mode;
        if (mode == 2) out[18] = out[22] = second_form ? 0x20 : 0x08;
        const uint32_t begin = mode == 2 ? 24 : 16;
        for (uint32_t i = 0; i < 2048; ++i) out[begin + i] = expected(fad, i);
        return true;
    }
    uint8_t expected(uint32_t fad, uint32_t i) const { return fad == boot_ && i < about.size() ? uint8_t(about[i]) : data_byte(fad, i); }

private:
    const GdTrack* track(uint32_t fad) const {
        for (const GdTrack& t : tracks_) if (fad >= t.first && fad < t.end) return &t;
        return nullptr;
    }
    Kind kind_;
    std::vector<GdTrack> tracks_;
    uint32_t boot_, low_end_, high_end_;
};

// Data and music in the first area; data, two tracks of music and data in the second one.
inline TestDisc gd_rom() {
    return TestDisc(GdDisc::Kind::gd_rom,
                    {{1, 4, false, 150, 600}, {2, 0, false, 750, 1000}, {3, 4, true, 45150, 45500}, {4, 0, true, 45650, 45800}, {5, 0, true, 45800, 45900}, {6, 4, true, 46050, 47000}}, 45150, 1000, 549300);
}
// A CD that was written twice: music, then data.
inline TestDisc written_cd() {
    TestDisc disc(GdDisc::Kind::cd_rom, {{1, 0, false, 150, 450}, {2, 4, true, 11852, 12352}}, 11852, 12352, 12352);
    disc.mode = 2;
    return disc;
}
inline TestDisc music_cd() { return TestDisc(GdDisc::Kind::cd_audio, {{1, 0, true, 150, 1150}, {2, 0, true, 1150, 2000}}, 150, 2000, 2000); }

// The bytes of `count` sectors of data.
inline std::vector<uint8_t> sectors_of(const TestDisc& disc, uint32_t fad, uint32_t count) {
    std::vector<uint8_t> bytes;
    bytes.reserve(count * 2048);
    for (uint32_t s = 0; s < count; ++s) for (uint32_t i = 0; i < 2048; ++i) bytes.push_back(disc.expected(fad + s, i));
    return bytes;
}

// A thousand sectors a second, eight of them in the drive's memory, and round numbers of cycles for everything.
inline constexpr uint64_t kSectorTime = kClock / 1000, kSeekTime = kClock / 10000, kSpinUpTime = kClock / 100;
inline system::GdDriveSettings round_times() {
    system::GdDriveSettings s;
    s.rate = 2048 * 1000;
    s.bus_rate = uint32_t(kClock);                                 // a byte in each cycle
    s.buffer = 8 * 2048;
    s.seek_microseconds = 100;
    s.spin_up_microseconds = 10000;
    s.scan_speed = 8;
    s.sound_slack = 100;
    return s;
}

}  // namespace nue::legacy::dreamcast::test
