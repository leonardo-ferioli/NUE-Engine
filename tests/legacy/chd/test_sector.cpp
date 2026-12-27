// Whole sectors made of what an image keeps of them: each check and each line of the error correction against its definition, addresses, and where the data are.
#include "chd_writer.hpp"

#include "sector.hpp"

#include <initializer_list>

namespace chd = nue::legacy::chd;
using chd_test::Bytes;

namespace {

chd::TrackInfo track(uint8_t mode, uint32_t bytes) {
    chd::TrackInfo t;
    t.mode = mode;
    t.audio = mode == 0;
    t.sector_bytes = bytes;
    return t;
}

// `bytes` of data as read_frame() gives them.
Bytes frame(uint32_t bytes, uint32_t seed) {
    Bytes b(2352, 0);
    for (uint32_t i = 0; i < bytes; ++i) b[i] = uint8_t((i * 167 + seed * 31) >> 3 ^ i);
    return b;
}

bool head(const Bytes& s, std::initializer_list<int> four) {
    for (size_t i = 0; i < 12; ++i) if (s[i] != (i == 0 || i == 11 ? 0 : 0xFF)) return false;
    size_t at = 12;
    for (const int b : four) if (s[at++] != b) return false;
    return true;
}

}  // namespace

TEST_CASE(mode_1) {
    for (const uint32_t seed : {0u, 1u, 7u}) {
        const Bytes data = frame(2048, seed);
        Bytes s = data;
        chd::complete_sector(track(1, 2048), 16, s.data());
        CHECK(head(s, {0x00, 0x02, 0x16, 0x01}));                  // sector 16 is 2 seconds and 16 frames after the beginning
        CHECK(std::memcmp(&s[16], &data[0], 2048) == 0);
        CHECK_EQ(chd_test::little(&s[2064]), chd_test::sector_check(&s[0], 2064));
        CHECK(chd_test::slice(s, 2068, 8) == Bytes(8, 0));
        CHECK(chd_test::correction_is_right(s.data()));
        s[100] ^= 1;
        CHECK(!chd_test::correction_is_right(s.data()));           // the test would see one wrong bit
        CHECK_EQ(chd::data_offset(track(1, 2048), data.data()), 0u);
    }
    // The same as the sector that the tests build by themselves.
    Bytes s(2352, 0);
    std::memset(&s[0], 0x5A, 2048);
    chd::complete_sector(track(1, 2048), 75 * 60 * 9 + 75 * 57 + 74, s.data());                                // 9:57:74, and the two seconds
    CHECK(s == chd_test::mode1_sector(0x09, 0x59, 0x74, 0x5A));
}

TEST_CASE(mode_2_form_1) {
    const Bytes data = frame(2048, 3);
    Bytes s = data;
    chd::complete_sector(track(2, 2048), 75 * 60 - 150, s.data());
    CHECK(head(s, {0x01, 0x00, 0x00, 0x02, 0, 0, 8, 0, 0, 0, 8, 0}));
    CHECK(std::memcmp(&s[24], &data[0], 2048) == 0);
    CHECK_EQ(chd_test::little(&s[2072]), chd_test::sector_check(&s[16], 2056));
    CHECK(chd_test::correction_is_right(s.data()));
    // The header does not count: with another address the correction is the same.
    Bytes other = data;
    chd::complete_sector(track(2, 2048), 5000, other.data());
    CHECK(chd_test::slice(s, 16, 2336) == chd_test::slice(other, 16, 2336));
    CHECK(s != other);
}

TEST_CASE(the_other_lengths) {
    const Bytes mixed = frame(2336, 4);
    Bytes s = mixed;
    chd::complete_sector(track(2, 2336), 0, s.data());
    CHECK(head(s, {0x00, 0x02, 0x00, 0x02}));
    CHECK(chd_test::slice(s, 16, 2336) == chd_test::slice(mixed, 0, 2336));
    CHECK_EQ(chd::data_offset(track(2, 2336), mixed.data()), 8u);

    const Bytes form2 = frame(2324, 5);
    s = form2;
    chd::complete_sector(track(2, 2324), 1, s.data());
    CHECK(head(s, {0x00, 0x02, 0x01, 0x02, 0, 0, 0x20, 0, 0, 0, 0x20, 0}));
    CHECK(chd_test::slice(s, 24, 2324) == chd_test::slice(form2, 0, 2324));
    CHECK_EQ(chd_test::little(&s[2348]), 0u);
    CHECK_EQ(chd::data_offset(track(2, 2324), form2.data()), 0u);

    for (const uint8_t mode : {uint8_t(0), uint8_t(1), uint8_t(2)}) {
        const Bytes whole = frame(2352, 6);
        s = whole;
        chd::complete_sector(track(mode, 2352), 9, s.data());
        CHECK(s == whole);
    }
}

TEST_CASE(where_the_data_are_in_a_whole_sector) {
    Bytes s(2352, 0);
    CHECK_EQ(chd::data_offset(track(1, 2352), s.data()), 16u);     // no header: as the track says
    CHECK_EQ(chd::data_offset(track(2, 2352), s.data()), 24u);
    s[15] = 1;
    CHECK_EQ(chd::data_offset(track(2, 2352), s.data()), 16u);     // the header counts
    s[15] = 2;
    CHECK_EQ(chd::data_offset(track(1, 2352), s.data()), 24u);
}

TEST_CASE(empty_sectors) {
    Bytes s(2352, 0xEE);
    chd::empty_sector(1, 150, s.data());
    CHECK(s == chd_test::mode1_sector(0x00, 0x04, 0x00, 0));
    s.assign(2352, 0xEE);
    chd::empty_sector(2, 150, s.data());
    CHECK(head(s, {0x00, 0x04, 0x00, 0x02, 0, 0, 0x20, 0, 0, 0, 0x20, 0}));
    CHECK(chd_test::slice(s, 24, 2328) == Bytes(2328, 0));
}

TEST_MAIN_BEGIN
    RUN(mode_1);
    RUN(mode_2_form_1);
    RUN(the_other_lengths);
    RUN(where_the_data_are_in_a_whole_sector);
    RUN(empty_sectors);
TEST_MAIN_END
