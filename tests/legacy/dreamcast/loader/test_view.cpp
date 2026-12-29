// The disc as the module `disc` sees one: where the file system's descriptors are found, tracks, positions.
#include "loader_images.hpp"

#include "nue_legacy/dreamcast/loader/boot_info.hpp"

using namespace loader_test;
namespace disc = nue::legacy::disc;

TEST_CASE(where_the_descriptors_are) {
    Bytes third = boot_area();
    const Bytes rest = noise(30 * 2048, 21);
    add(third, rest);
    const TestDisc d = gd_rom(third, noise(5 * 2048, 22));
    const auto gd = d.open();
    const auto view = dreamcast::boot_view(*gd);
    uint8_t a[2048];
    for (uint32_t i = 0; i < 16; ++i) CHECK(view->read_data(16 + i, a) && !std::memcmp(a, rest.data() + i * 2048, 2048));        // behind the boot area
    CHECK(view->read_data(15, a) && !std::memcmp(a, d.tracks[0].sector(165), 2048));                                              // every other sector is itself
    CHECK(view->read_data(32, a) && !std::memcmp(a, d.tracks[0].sector(182), 2048));
    CHECK(view->read_data(45000, a) && !std::memcmp(a, third.data(), 2048));
    CHECK(view->read_data(45016, a) && !std::memcmp(a, rest.data(), 2048));
    CHECK(view->read_data(kLastTrack - 150 + 4, a) && !std::memcmp(a, d.tracks[4].sector(kLastTrack + 4), 2048));
    CHECK(!view->read_data(kFourthTrack - 150, a));                // sound
    CHECK(!view->read_data(view->sectors(), a) && !view->read_data(UINT32_MAX, a) && !view->read_data(UINT32_MAX - 149, a));
    uint8_t raw[2352];
    CHECK(view->read_raw(16, raw) && !std::memcmp(raw + 16, rest.data(), 2048));
    CHECK(view->read_raw(kFourthTrack - 150, raw) && !std::memcmp(raw, d.tracks[3].sector(kFourthTrack), 2352));
    CHECK(!view->read_raw(UINT32_MAX, raw));
}

TEST_CASE(tracks) {
    const auto gd = gd_rom(boot_area()).open();
    const auto view = dreamcast::boot_view(*gd);
    CHECK_EQ(view->sectors(), 549150u);
    CHECK_EQ(view->tracks().size(), size_t(3));
    CHECK(view->tracks()[0].kind == disc::TrackKind::mode1 && view->tracks()[0].first == 0 && view->tracks()[0].sectors == 450);
    CHECK(view->tracks()[1].kind == disc::TrackKind::audio && view->tracks()[1].first == 450 && view->tracks()[1].sectors == 310);
    CHECK(view->tracks()[2].number == 3 && view->tracks()[2].first == 45000 && view->tracks()[2].sectors == 16);
    const auto cd = boot_cd(boot_area()).open();
    CHECK(dreamcast::boot_view(*cd)->tracks()[1].kind == disc::TrackKind::mode2);
}

TEST_CASE(positions) {
    const auto gd = gd_rom(boot_area()).open();
    const auto view = dreamcast::boot_view(*gd);
    const auto q = [&](uint32_t sector) {
        Bytes b(12);
        view->read_q(sector, b.data());
        CHECK_EQ(uint16_t(~checksum16(b.data(), 10, 0)), b[10] << 8 | b[11]);
        return b;
    };
    Bytes b = q(0);
    CHECK((Bytes(b.begin(), b.begin() + 10) == Bytes{0x41, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00}));
    b = q(449);                                                    // 5 seconds and 74 frames into the first track
    CHECK((Bytes(b.begin(), b.begin() + 10) == Bytes{0x41, 0x01, 0x01, 0x00, 0x05, 0x74, 0x00, 0x00, 0x07, 0x74}));
    b = q(450 + 76);
    CHECK((Bytes(b.begin(), b.begin() + 10) == Bytes{0x01, 0x02, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0x09, 0x01}));
    b = q(45000);
    CHECK((Bytes(b.begin(), b.begin() + 10) == Bytes{0x41, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00, 0x10, 0x02, 0x00}));
    b = q(549150);                                                 // the lead-out: 122 minutes, whose first digit is more than 9
    CHECK((Bytes(b.begin(), b.begin() + 10) == Bytes{0x41, 0xAA, 0x01, 0x00, 0x00, 0x00, 0x00, 0xC2, 0x04, 0x00}));
}

TEST_MAIN_BEGIN
    RUN(where_the_descriptors_are);
    RUN(tracks);
    RUN(positions);
TEST_MAIN_END
