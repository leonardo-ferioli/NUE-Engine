// Image over files that the test writes: tracks at multiples of 4 frames, audio turned round, subcode, few bytes a sector, a DVD, the cache, and the older versions of the format.
#include "chd_writer.hpp"

#include "nue_legacy/chd/chd.hpp"

namespace chd = nue::legacy::chd;
using namespace chd_test;

namespace {

// Frame n of an image whose bytes are all different enough: 2352 of the sector and 96 of subcode.
Bytes frame(uint32_t n) {
    Bytes b(kFrame);
    for (uint32_t i = 0; i < kFrame; ++i) b[i] = uint8_t(n * 37 + i * 5 + (i >> 8) * 11);
    return b;
}
Bytes frames(uint32_t count) {
    Bytes b;
    for (uint32_t n = 0; n < count; ++n) add(b, frame(n));
    return b;
}
Bytes swapped(Bytes b) {
    for (size_t i = 0; i + 1 < b.size(); i += 2) std::swap(b[i], b[i + 1]);
    return b;
}
Bytes read(chd::Image& image, uint32_t n) {
    Bytes b(2352, 0xEE);
    CHECK(image.read_frame(n, b.data()));
    return b;
}
std::unique_ptr<chd::Image> open(const std::string& path) {
    std::string error;
    auto image = chd::Image::open(path, &error);
    CHECK_STR(error.c_str(), "");
    CHECK(image != nullptr);
    return image;
}

}  // namespace

TEST_CASE(tracks_of_a_cd) {
    const Folder folder;
    const std::vector<Record> records = {line("CHT2", "TRACK:1 TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:9 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0"),
                                         line("CHT2", "TRACK:2 TYPE:AUDIO SUBTYPE:RW_RAW FRAMES:6 PREGAP:2 PGTYPE:VAUDIO PGSUB:NONE POSTGAP:0")};
    const auto image = open(folder.write("a.chd", plain_image(frames(20), kHunk, kFrame, records)));
    if (!image) return;
    CHECK_EQ(image->frames(), 20u);
    CHECK(!image->dvd());
    CHECK_EQ(image->tracks().size(), size_t(2));
    CHECK_EQ(image->tracks()[1].image_frame, 12u);
    for (const uint32_t n : {0u, 7u, 8u, 11u}) CHECK(read(*image, n) == slice(frame(n), 0, 2352));
    // The samples of a CD have their low byte first, and the image has them the other way round.
    for (const uint32_t n : {12u, 13u, 17u, 19u}) CHECK(read(*image, n) == swapped(slice(frame(n), 0, 2352)));
    uint8_t out[2352], subcode[96];
    CHECK(!image->read_frame(20, out));
    CHECK(!image->read_frame(0xFFFFFFFF, out));
    CHECK(image->read_subcode(13, subcode));
    CHECK(std::memcmp(subcode, &frame(13)[2352], 96) == 0);
    CHECK(!image->read_subcode(5, subcode));                       // a track without any
    CHECK(!image->read_subcode(20, subcode));
}

TEST_CASE(sectors_that_are_kept_in_part) {
    const Folder folder;
    const std::vector<Record> records = {line("CHT2", "TRACK:1 TYPE:MODE1 SUBTYPE:RW_RAW FRAMES:4 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0"),
                                         line("CHT2", "TRACK:2 TYPE:MODE2_FORM_MIX SUBTYPE:NONE FRAMES:4 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0")};
    const auto image = open(folder.write("a.chd", plain_image(frames(8), kHunk, kFrame, records)));
    if (!image) return;
    Bytes expected = slice(frame(2), 0, 2048);
    expected.resize(2352, 0);
    CHECK(read(*image, 2) == expected);
    uint8_t subcode[96];
    CHECK(image->read_subcode(2, subcode));
    CHECK(std::memcmp(subcode, &frame(2)[2048], 96) == 0);         // right behind the data
    expected = slice(frame(5), 0, 2336);
    expected.resize(2352, 0);
    CHECK(read(*image, 5) == expected);
}

TEST_CASE(a_dvd) {
    const Folder folder;
    Bytes data;
    for (uint32_t i = 0; i < 6 * 2048; ++i) data.push_back(uint8_t(i / 2048 * 40 + i % 251));
    const auto image = open(folder.write("a.chd", plain_image(data, 4096, 2048, {{"DVD ", {0}}})));
    if (!image) return;
    CHECK(image->dvd());
    CHECK_EQ(image->frames(), 6u);
    CHECK_EQ(image->tracks().size(), size_t(1));
    CHECK_EQ(image->tracks()[0].frames, 6u);
    for (uint32_t n = 0; n < 6; ++n) {
        Bytes expected = slice(data, size_t(n) * 2048, 2048);
        expected.resize(2352, 0);
        CHECK(read(*image, n) == expected);
    }
    uint8_t out[2352];
    CHECK(!image->read_frame(6, out));
    CHECK(!image->read_subcode(0, out));
}

TEST_CASE(any_order_with_any_cache) {
    const Folder folder;
    constexpr uint32_t count = 8 * 9;
    const std::string path = folder.write("a.chd", plain_image(frames(count), kHunk, kFrame, {line("CHTR", "TRACK:1 TYPE:MODE2_RAW SUBTYPE:NONE FRAMES:72")}));
    for (const uint32_t cached : {0u, 1u, 2u, 5u, 100u}) {
        chd::OpenOptions options;
        options.cached_hunks = cached;
        std::string error;
        const auto image = chd::Image::open(path, &error, options);
        CHECK(image != nullptr);
        if (!image) continue;
        uint32_t n = 1;
        for (int i = 0; i < 400; ++i) {
            n = (n * 29 + 17) % 76;                                // now and then beyond the end
            Bytes b(2352, 0);
            CHECK_EQ(image->read_frame(n, b.data()), n < count);
            if (n < count) CHECK(b == slice(frame(n), 0, 2352));
        }
    }
}

TEST_CASE(version_4_with_texts) {
    const Folder folder;
    Bytes runs, same;                                              // hunk 1: runs, which the test can compress; hunk 2: eight bytes again and again
    for (uint32_t i = 0; i < kHunk; ++i) runs.push_back(uint8_t(i / 200));
    const uint8_t eight[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    for (uint32_t i = 0; i < kHunk; ++i) same.push_back(eight[i % 8]);
    const Bytes first = frames(8);
    const std::vector<Record> records = {line("CHTR", "TRACK:1 TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:24"), line("CHTR", "TRACK:2 TYPE:AUDIO SUBTYPE:NONE FRAMES:8")};
    for (const uint32_t version : {3u, 4u}) {
        for (const uint32_t compression : {1u, 2u}) {
            const std::vector<OldHunk> hunks = {{2, first, first, 0}, {1, deflate_runs(runs), runs, 0}, {3, {}, same, 0x0102030405060708}, {4, {}, runs, 1}};
            const auto image = open(folder.write("a.chd", old_image(version, compression, hunks, kHunk, records)));
            if (!image) continue;
            CHECK_EQ(image->frames(), 32u);
            CHECK(read(*image, 3) == slice(frame(3), 0, 2352));
            CHECK(read(*image, 10) == slice(runs, 2 * kFrame, 2352));
            CHECK(read(*image, 23) == slice(same, 7 * kFrame, 2352));
            CHECK(read(*image, 26) == swapped(slice(runs, 2 * kFrame, 2352)));
        }
    }
}

TEST_CASE(version_3_with_a_table) {
    const Folder folder;
    const Bytes data = frames(16);
    Record table{"CHCD", {}};
    const uint32_t words[1 + 2 * 6] = {2, 1, 2, 2352, 0, 6, 2, 7, 2, 2352, 0, 8, 0};
    for (size_t i = 0; i < 1 + 99 * 6; ++i) { const uint32_t v = i < std::size(words) ? words[i] : 0; for (int b = 0; b < 4; ++b) table.bytes.push_back(uint8_t(v >> b * 8)); }
    const Bytes a = slice(data, 0, kHunk), b = slice(data, kHunk, kHunk);
    const auto image = open(folder.write("a.chd", old_image(3, 0, {{2, a, a, 0}, {2, b, b, 0}}, kHunk, {table})));
    if (!image) return;
    CHECK_EQ(image->tracks().size(), size_t(2));
    CHECK_EQ(image->tracks()[1].image_frame, 8u);
    CHECK(read(*image, 5) == slice(frame(5), 0, 2352));
    CHECK(read(*image, 9) == swapped(slice(frame(9), 0, 2352)));
}

TEST_CASE(audio_of_the_first_gd_roms) {
    const Folder folder;
    const std::string text = "TRACK:1 TYPE:AUDIO SUBTYPE:NONE FRAMES:8 PAD:0 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0";
    const auto old = open(folder.write("a.chd", plain_image(frames(8), kHunk, kFrame, {line("CHGT", text)})));
    const auto now = open(folder.write("b.chd", plain_image(frames(8), kHunk, kFrame, {line("CHGD", text)})));
    if (!old || !now) return;
    CHECK(read(*old, 3) == slice(frame(3), 0, 2352));
    CHECK(read(*now, 3) == swapped(slice(frame(3), 0, 2352)));
}

TEST_MAIN_BEGIN
    RUN(tracks_of_a_cd);
    RUN(sectors_that_are_kept_in_part);
    RUN(a_dvd);
    RUN(any_order_with_any_cache);
    RUN(version_4_with_texts);
    RUN(version_3_with_a_table);
    RUN(audio_of_the_first_gd_roms);
TEST_MAIN_END
