// Compressed images through the adapter of loader/chd.hpp: a GD-ROM, whose image fills the first area up to where the second one begins, and CDs whose image does not say where their sessions lie. The images are written by
// the helpers of the module chd's own tests, without compression.
#include "chd/chd_writer.hpp"
#include "loader_images.hpp"

#include "nue_legacy/dreamcast/loader/boot_info.hpp"
#include "nue_legacy/dreamcast/loader/chd.hpp"

using namespace loader_test;
namespace chd = nue::legacy::chd;

// One track as the image has it: frames of 2448 bytes, each track up to a multiple of 4; samples with the high byte first.
static void add_track(Bytes& image, const Track& t, uint32_t sector_bytes, uint32_t empty = 0) {
    const Bytes kept = stored_track(t, sector_bytes, true);
    for (size_t at = 0; at < kept.size(); at += sector_bytes) {
        image.insert(image.end(), kept.begin() + std::ptrdiff_t(at), kept.begin() + std::ptrdiff_t(at + sector_bytes));
        image.resize((image.size() + chd_test::kFrame - 1) / chd_test::kFrame * chd_test::kFrame, 0);
    }
    image.resize(image.size() + size_t(empty) * chd_test::kFrame, 0);
    while (image.size() / chd_test::kFrame % 4) image.resize(image.size() + chd_test::kFrame, 0);
}
static std::string described(size_t number, const std::string& type, uint32_t frames, uint32_t pregap, uint32_t pad) {
    return "TRACK:" + std::to_string(number) + " TYPE:" + type + " SUBTYPE:NONE FRAMES:" + std::to_string(frames) + " PAD:" + std::to_string(pad) + " PREGAP:" + std::to_string(pregap) + " PGTYPE:MODE1 PGSUB:NONE POSTGAP:0";
}
using chd_test::line;                                              // a record: its tag, its text

TEST_CASE(a_gd_rom) {
    const Folder folder("chd");
    Bytes third = boot_area();
    add(third, noise(9 * 2048, 3));
    // A first area that begins late, so that the image has only a few empty frames instead of 44090: what counts is that the second one begins at 45150.
    TestDisc d = gd_rom(third);
    d.tracks[0].bytes = noise(30 * 2048, 1);
    d.tracks[1] = sound(330, 21, 2);
    for (const uint32_t bytes : {2352u, 2048u}) {
        Bytes image;
        add_track(image, d.tracks[0], bytes);
        add_track(image, d.tracks[1], 2352, 9);
        add_track(image, d.tracks[2], bytes);
        const std::string type = bytes == 2048 ? "MODE1" : "MODE1_RAW";
        const std::string path = folder.write("disc.chd", chd_test::plain_image(image, chd_test::kHunk, chd_test::kFrame, {line("CHGD", described(1, type, 30, 0, 0)), line("CHGD", described(2, "AUDIO", 30, 150, 9)), line("CHGD", described(3, type, 25, 0, 0))}));
        std::string error;
        auto opened = chd::Image::open(path, &error);
        CHECK(opened != nullptr);
        if (!opened) { std::printf("  %s\n", error.c_str()); return; }
        for (const bool owned : {false, true}) {
            const auto disc = owned ? dreamcast::from_chd(std::shared_ptr<chd::Image>(std::move(opened)), &error) : dreamcast::from_chd(*opened, &error);
            CHECK(disc != nullptr);
            if (!disc) { std::printf("  %s\n", error.c_str()); return; }
            CHECK(disc->kind() == dreamcast::GdDisc::Kind::gd_rom);
            CHECK_EQ(disc->tracks().size(), size_t(3));
            if (disc->tracks().size() != 3) return;
            CHECK(disc->tracks()[0].first == 150 && disc->tracks()[1].first == 330 && disc->tracks()[2].first == 45150);
            CHECK(disc->tracks()[1].end == 360 && disc->tracks()[2].end == 45175 && disc->lead_out(false) == 360);
            uint32_t wrong = 0;
            uint8_t s[2352];
            for (const Track& t : d.tracks) for (uint32_t fad = t.first; fad < t.end(); ++fad) wrong += t.audio ? !disc->read_raw(fad, s) || std::memcmp(s, t.sector(fad), 2352) : !disc->read_data(fad, s) || std::memcmp(s, t.sector(fad), 2048);
            CHECK_EQ(wrong, 0u);
            CHECK(disc->read_raw(355, s) && std::all_of(s, s + 2352, [](uint8_t b) { return b == 0; }));       // where the image was filled up
            dreamcast::BootInfo info;
            CHECK(dreamcast::read_boot_info(*disc, &info, &error));
        }
    }
}

TEST_CASE(a_cd) {
    const Folder folder("chd_cd");
    const TestDisc d = boot_cd(boot_area());
    Bytes image;
    for (const Track& t : d.tracks) add_track(image, t, 2352);
    const chd_test::Record first = line("CHT2", described(1, "AUDIO", 302, 0, 0)), second = line("CHT2", described(2, "MODE2_RAW", 16, 0, 0));
    const std::vector<std::vector<chd_test::Record>> kinds = {{first, second}, {line("CHSE", "SESSION:1 TRACK:1"), first, line("CHSE", "SESSION:2 TRACK:2"), second}};
    for (const auto& records : kinds) {
        std::string error;
        auto opened = chd::Image::open(folder.write("cd.chd", chd_test::plain_image(image, chd_test::kHunk, chd_test::kFrame, records)), &error);
        const auto disc = opened ? dreamcast::from_chd(std::shared_ptr<chd::Image>(std::move(opened)), &error) : nullptr;
        CHECK(disc != nullptr);
        if (!disc) { std::printf("  %s\n", error.c_str()); return; }
        CHECK(disc->kind() == dreamcast::GdDisc::Kind::cd_rom);
        CHECK_EQ(disc->boot_area(), kCdData);
        CHECK(!disc->tracks()[0].high_density && disc->tracks()[1].high_density);
        dreamcast::BootInfo info;
        CHECK(dreamcast::read_boot_info(*disc, &info, &error));
        uint8_t s[2352];
        CHECK(disc->read_raw(151, s) && !std::memcmp(s, d.tracks[0].sector(151), 2352));
    }
}

TEST_MAIN_BEGIN
    RUN(a_gd_rom);
    RUN(a_cd);
TEST_MAIN_END
