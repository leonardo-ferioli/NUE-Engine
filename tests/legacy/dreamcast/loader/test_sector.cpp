// Whole sectors made out of what images keep of them: the codes that find and correct errors against their definitions (ECMA-130, annex A, as the tests of the module chd compute them), addresses, and the data in them.
#include "chd/chd_writer.hpp"
#include "loader_images.hpp"

using namespace loader_test;

static std::unique_ptr<dreamcast::GdDisc> one_track(Bytes bytes, uint32_t sector_bytes, uint8_t mode, uint32_t first) {
    dreamcast::TrackImage t;
    t.sectors = uint32_t(bytes.size() / sector_bytes);
    t.data = dreamcast::track_data(std::move(bytes), sector_bytes);
    t.sector_bytes = sector_bytes;
    t.mode = mode;
    t.first = first;
    std::vector<dreamcast::TrackImage> tracks;
    tracks.push_back(std::move(t));
    return dreamcast::disc_from_tracks(std::move(tracks), first == 45150);
}
static bool has_address(const uint8_t* raw, uint8_t minute, uint8_t second, uint8_t frame, uint8_t mode) {
    return raw[0] == 0 && raw[11] == 0 && std::all_of(raw + 1, raw + 11, [](uint8_t b) { return b == 0xFF; }) && raw[12] == minute && raw[13] == second && raw[14] == frame && raw[15] == mode;
}

TEST_CASE(mode_1) {
    const Bytes bytes = noise(4 * 2048, 11);
    const auto disc = one_track(bytes, 2048, 1, 45150);
    CHECK(disc != nullptr);
    if (!disc) return;
    uint8_t raw[2352];
    for (uint32_t i = 0; i < 4; ++i) {
        CHECK(disc->read_raw(45150 + i, raw));
        CHECK(has_address(raw, 0x10, 0x02, uint8_t(i), 1));        // 45150 frames are 10 minutes and 2 seconds
        CHECK(!std::memcmp(raw + 16, bytes.data() + i * 2048, 2048));
        CHECK_EQ(chd_test::sector_check(raw, 2064), get_little(raw + 2064));
        CHECK(std::all_of(raw + 2068, raw + 2076, [](uint8_t b) { return b == 0; }));
        CHECK(chd_test::correction_is_right(raw));
    }
}

TEST_CASE(mode_2) {
    const Bytes bytes = noise(3 * 2048, 12);
    const auto disc = one_track(bytes, 2048, 2, 11852);
    CHECK(disc != nullptr);
    if (!disc) return;
    uint8_t raw[2352], data[2048];
    CHECK(disc->read_raw(11854, raw) && disc->read_data(11854, data));
    CHECK(has_address(raw, 0x02, 0x38, 0x04, 2));                  // 11854 = (2 * 60 + 38) * 75 + 4
    CHECK(raw[18] == 8 && raw[22] == 8 && !raw[16] && !raw[17] && !raw[19]);
    CHECK(!std::memcmp(raw + 24, bytes.data() + 4096, 2048) && !std::memcmp(data, bytes.data() + 4096, 2048));
    CHECK_EQ(chd_test::sector_check(raw + 16, 2056), get_little(raw + 2072));
    CHECK(chd_test::correction_is_right(raw));
}

TEST_CASE(kept_in_part) {
    uint8_t raw[2352], data[2048];
    const Bytes subheader_on = noise(2 * 2336, 13);
    auto disc = one_track(subheader_on, 2336, 1, 11852);           // whatever the mode is called: only mode 2 is kept this way
    CHECK(disc && disc->read_raw(11853, raw) && disc->read_data(11853, data));
    CHECK(has_address(raw, 0x02, 0x38, 0x03, 2));
    CHECK(!std::memcmp(raw + 16, subheader_on.data() + 2336, 2336) && !std::memcmp(data, subheader_on.data() + 2336 + 8, 2048));
    const Bytes form2 = noise(2 * 2324, 14);
    disc = one_track(form2, 2324, 2, 11852);
    CHECK(disc && disc->read_raw(11853, raw) && disc->read_data(11853, data));
    CHECK(raw[15] == 2 && raw[18] == 0x20 && raw[22] == 0x20 && !get_little(raw + 2348));
    CHECK(!std::memcmp(raw + 24, form2.data() + 2324, 2324) && !std::memcmp(data, form2.data() + 2324, 2048));
}

// A whole sector says its mode itself; without a synchronization the track's is believed.
TEST_CASE(the_mode_in_the_sector) {
    const Bytes bytes = noise(2048, 15);
    uint8_t data[2048], raw[2352];
    for (const uint8_t written : {uint8_t(1), uint8_t(2)}) for (const uint8_t said : {uint8_t(1), uint8_t(2)}) {
        const Bytes s = raw_sector(bytes.data(), 150, written);
        auto disc = one_track(s, 2352, said, 150);
        CHECK(disc && disc->read_data(150, data) && !std::memcmp(data, bytes.data(), 2048));
        CHECK(disc && disc->read_raw(150, raw) && !std::memcmp(raw, s.data(), 2352));
    }
    Bytes s = raw_sector(bytes.data(), 150, 2);
    s[5] = 0;
    const auto disc = one_track(s, 2352, 2, 150);
    CHECK(disc && disc->read_data(150, data) && !std::memcmp(data, bytes.data(), 2048));
}

TEST_MAIN_BEGIN
    RUN(mode_1);
    RUN(mode_2);
    RUN(kept_in_part);
    RUN(the_mode_in_the_sector);
TEST_MAIN_END
