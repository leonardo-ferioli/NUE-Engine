// Images that cannot be read, or not all of them: each says what is wrong, nothing that is wrong is given as right, and no file ends the program.
#include "chd_writer.hpp"
#include "codec_data.inc"

#include "nue_legacy/chd/chd.hpp"

namespace chd = nue::legacy::chd;
using namespace chd_test;

namespace {

std::string refused(const std::string& path) {
    std::string error;
    const auto image = chd::Image::open(path, &error);
    CHECK(image == nullptr);
    std::string of_disc;
    CHECK(chd::open_disc(path, &of_disc) == nullptr);
    CHECK(of_disc == error);
    CHECK(chd::Image::open(path, nullptr) == nullptr);             // nobody has to want the message
    CHECK(!image || error.empty());
    return image ? "" : error;
}

Record data_track(uint32_t frames) { return line("CHTR", "TRACK:1 TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:" + std::to_string(frames)); }

Bytes whole_pattern() {
    Bytes b;
    for (uint32_t f = 0; f < 8; ++f) for (uint32_t i = 0; i < 2352; ++i) b.push_back(test_pattern(f, i));
    return with_subcode(b);
}
Bytes deflated() { return cd_codec(0, Bytes(cd_deflate, cd_deflate + sizeof cd_deflate), deflate_runs(Bytes(768, 0))); }

}  // namespace

TEST_CASE(files_that_are_no_image) {
    const Folder folder;
    CHECK(contains(refused(folder.name("nothing.chd")), "cannot open"));
    CHECK(contains(refused(folder.write("a.chd", {})), "a.chd"));
    CHECK(contains(refused(folder.write("a.chd", Bytes(4096, 0x55))), "not a compressed disc image"));

    const Bytes good = plain_image(whole_pattern(), kHunk, kFrame, {data_track(8)});
    Bytes bad = good;
    bad[15] = 9;
    CHECK(contains(refused(folder.write("a.chd", bad)), "version"));
    bad = good;
    bad[11] = 77;                                                  // the header's length
    CHECK(contains(refused(folder.write("a.chd", bad)), "header"));
    CHECK(contains(refused(folder.write("a.chd", slice(good, 0, 60))), "cut short"));
    bad = good;
    set(bad, 40, good.size() * 2, 8);                              // a table beyond the end
    CHECK(contains(refused(folder.write("a.chd", bad)), "cut short"));
    bad = good;
    set(bad, 56, kHunk + 1, 4);                                    // hunks that hold no whole sector
    CHECK(contains(refused(folder.write("a.chd", bad)), "whole sectors"));
    bad = good;
    set(bad, 48, 0, 8);                                            // no records
    CHECK(contains(refused(folder.write("a.chd", bad)), "tracks"));
    CHECK(contains(refused(folder.write("a.chd", plain_image(whole_pattern(), kHunk, kFrame, {data_track(9)}))), "shorter"));
    std::string error;
    CHECK(chd::Image::open(folder.write("a.chd", good), &error) != nullptr);                                   // and the good one opens
}

TEST_CASE(a_difference_to_another_image) {
    const Folder folder;
    Bytes image = plain_image(whole_pattern(), kHunk, kFrame, {data_track(8)});
    image[104] = 1;                                                // the hash of the parent
    CHECK(contains(refused(folder.write("a.chd", image)), "parent"));
}

TEST_CASE(a_codec_that_nobody_knows) {
    const Folder folder;
    const Bytes hunk = whole_pattern();
    const Bytes image = packed_image({"cdzl", "cdqq"}, {packed(0, deflated(), hunk)}, hunk.size(), kHunk, kFrame, {data_track(8)});
    CHECK(contains(refused(folder.write("a.chd", image)), "cdqq"));
    // A codec for CDs, and hunks that are not whole frames of a CD.
    const Bytes odd = packed_image({"cdzl"}, {unpacked(Bytes(4096, 1))}, 4096, 4096, 2048, {{"DVD ", {0}}});
    CHECK(contains(refused(folder.write("a.chd", odd)), "does not fit"));
}

TEST_CASE(a_damaged_table) {
    const Folder folder;
    const Bytes hunk = whole_pattern();
    Bytes image = packed_image({"cdzl"}, {packed(0, deflated(), hunk), same_as(0)}, hunk.size() * 2, kHunk, kFrame, {data_track(16)});
    image[image.size() - 3] ^= 0x10;
    CHECK(contains(refused(folder.write("a.chd", image)), "damaged"));
}

TEST_CASE(damaged_hunks) {
    // The middle one of three. The others are read, before and after, and what is damaged is never given.
    const Folder folder;
    const Bytes a = whole_pattern();
    Bytes b = a;
    b[5000] ^= 0xFF;
    for (int kind = 0; kind < 3; ++kind) {
        Bytes stored = deflated();
        uint16_t crc = hunk_crc(a);
        if (kind == 0) stored[200] ^= 0x40;                        // in the stream
        if (kind == 1) crc = uint16_t(crc + 1);                    // a stream that is right, of something else
        const Hunk middle = kind == 2 ? Hunk{Hunk::plain, b, crc, 0} : Hunk{Hunk::codec0, stored, crc, 0};
        std::string error;
        const auto image = chd::Image::open(folder.write("a.chd", packed_image({"cdzl"}, {packed(0, deflated(), a), middle, unpacked(b)}, a.size() * 3, kHunk, kFrame, {data_track(24)})), &error);
        CHECK(image != nullptr);
        if (!image) continue;
        uint8_t out[2352];
        for (int again = 0; again < 2; ++again) {
            for (uint32_t n = 0; n < 24; ++n) {
                const bool read = image->read_frame(n, out);
                CHECK_EQ(read, n < 8 || n >= 16);
                if (read) CHECK(std::memcmp(out, &(n < 8 ? a : b)[size_t(n % 8) * kFrame], 2352) == 0);
            }
        }
    }
}

TEST_CASE(old_images_have_checksums_too) {
    const Folder folder;
    const Bytes a = whole_pattern();
    Bytes b = a;
    b[7] ^= 1;
    std::string error;
    const auto image = chd::Image::open(folder.write("a.chd", old_image(4, 1, {{2, a, a, 0}, {2, a, b, 0}, {4, {}, a, 0}, {4, {}, a, 3}}, kHunk, {data_track(32)})), &error);
    CHECK(image != nullptr);
    if (!image) return;
    uint8_t out[2352];
    CHECK(image->read_frame(1, out));
    CHECK(!image->read_frame(9, out));
    CHECK(image->read_frame(17, out));
    CHECK(!image->read_frame(25, out));                            // the same as itself
}

TEST_CASE(references_without_end) {
    // A thousand hunks, each the same as the one before it. chdman never writes a second step, and each is a call inside another.
    const Folder folder;
    const Bytes hunk(4096, 7);
    std::vector<Hunk> hunks = {unpacked(hunk)};
    for (uint32_t i = 1; i < 1000; ++i) hunks.push_back(same_as(i - 1));
    const std::vector<Record> dvd = {{"DVD ", {0}}};
    CHECK(contains(refused(folder.write("a.chd", packed_image({"zlib"}, hunks, 4096 * 1000, 4096, 2048, dvd))), "damaged"));
    hunks.resize(4);
    std::string error;
    const auto image = chd::Image::open(folder.write("b.chd", packed_image({"zlib"}, hunks, 4096 * 4, 4096, 2048, dvd)), &error);
    CHECK(image != nullptr);
    uint8_t out[2352];
    if (image) CHECK(image->read_frame(7, out) && out[0] == 7 && out[2047] == 7);

    const Bytes a = whole_pattern();
    std::vector<OldHunk> old = {{2, a, a, 0}};
    for (uint32_t i = 1; i < 20; ++i) old.push_back({4, {}, a, i - 1});
    CHECK(contains(refused(folder.write("c.chd", old_image(4, 1, old, kHunk, {data_track(160)}))), "damaged"));
}

TEST_CASE(records_that_go_round) {
    const Folder folder;
    Bytes image = plain_image(whole_pattern(), kHunk, kFrame, {data_track(8)});
    const uint64_t first = 124 + 4;
    set(image, size_t(first + 8), first, 8);                       // the next record is the same one
    CHECK(contains(refused(folder.write("a.chd", image)), "records"));
}

// Every byte of the header, the records and the table, and some of the hunks, wrong one at a time; and the file cut everywhere. Whatever opens gives a sector as it was or none at all.
TEST_CASE(anything_wrong_anywhere) {
    const Folder folder;
    const Bytes a = whole_pattern();
    Bytes sectors;
    for (uint32_t i = 0; i < 8 * 2352; ++i) sectors.push_back(uint8_t(i / 500));
    const Bytes b = with_subcode(sectors);
    const Bytes good = packed_image({"cdlz", "cdzl", "cdfl", "cdzs"},
                                    {packed(0, cd_codec(0, Bytes(cd_lzma, cd_lzma + sizeof cd_lzma), deflate_runs(Bytes(768, 0))), a), packed(1, deflated(), a), same_as(0),
                                     packed(3, cd_codec(0, Bytes(cd_zstd, cd_zstd + sizeof cd_zstd), Bytes(subcode_zstd, subcode_zstd + sizeof subcode_zstd)), a), packed(1, cd_codec(0, deflate_runs(sectors), deflate_runs(Bytes(768, 0))), b)},
                                    kHunk * 5, kHunk, kFrame, {data_track(40)});
    uint32_t opened = 0, given = 0, wrong = 0;
    const auto look = [&](const Bytes& file) {
        const auto image = chd::Image::open(folder.write("a.chd", file), nullptr);
        if (!image) return;
        ++opened;
        // A changed record may name another type of track; the bytes that it says are kept are still the first ones of the sector.
        const chd::TrackInfo& track = image->tracks()[0];
        for (uint32_t n = 0; n < 40; n += 3) {
            Bytes out(2352, 0);
            if (!image->read_frame(n, out.data())) continue;
            ++given;
            const Bytes& hunk = n < 32 ? a : b;
            if (!track.audio && std::memcmp(out.data(), &hunk[size_t(n % 8) * kFrame], track.sector_bytes)) ++wrong;
        }
    };
    look(good);
    CHECK_EQ(opened, 1u);
    CHECK_EQ(given, 14u);
    const size_t hunks_begin = 124 + 16 + data_track(40).bytes.size();
    const size_t table = size_t(uint64_t(good[44]) << 24 | uint64_t(good[45]) << 16 | uint64_t(good[46]) << 8 | good[47]);
    uint32_t v = 1;
    for (size_t at = 0; at < good.size(); ++at) {
        if (at >= hunks_begin && at < table && at % 11) continue;
        v = v * 1664525 + 1013904223;
        Bytes file = good;
        file[at] = uint8_t(file[at] ^ (1u << (v >> 29)));
        look(file);
        if (at % 3 == 0) look(slice(good, 0, at));
    }
    CHECK_EQ(wrong, 0u);
    CHECK(opened > 100);
    CHECK(given > 1000);
}

TEST_MAIN_BEGIN
    RUN(files_that_are_no_image);
    RUN(a_difference_to_another_image);
    RUN(a_codec_that_nobody_knows);
    RUN(a_damaged_table);
    RUN(damaged_hunks);
    RUN(old_images_have_checksums_too);
    RUN(references_without_end);
    RUN(records_that_go_round);
    RUN(anything_wrong_anywhere);
TEST_MAIN_END
