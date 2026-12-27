// Every codec that chdman gives to discs, for a CD and for a DVD, in one image each time with a hunk that is not compressed and one that repeats another; and the sectors whose synchronization and correction the
// image leaves out. The hunks come from the small encoders of chd_writer.hpp, and from zlib, 7-Zip and Zstandard by way of codec_data.inc.
#include "chd_writer.hpp"
#include "codec_data.inc"

#include "nue_legacy/chd/chd.hpp"

namespace chd = nue::legacy::chd;
using namespace chd_test;

namespace {

template <size_t N> Bytes bytes(const uint8_t (&data)[N]) { return Bytes(data, data + N); }

Bytes pattern(uint32_t frames, uint32_t each) {
    Bytes b;
    for (uint32_t f = 0; f < frames; ++f) for (uint32_t i = 0; i < each; ++i) b.push_back(test_pattern(f, i));
    return b;
}
Bytes runs(uint32_t length, uint32_t seed) {
    Bytes b;
    for (uint32_t i = 0; i < length; ++i) b.push_back(uint8_t(i / 300 * 7 + seed));
    return b;
}
// Samples as FLAC gives them; the image has each with its high byte first.
Bytes high_first(const std::vector<int16_t>& samples) {
    Bytes b;
    for (const int16_t s : samples) { b.push_back(uint8_t(uint16_t(s) >> 8)); b.push_back(uint8_t(s)); }
    return b;
}
std::vector<int16_t> noise(size_t samples, uint32_t v) {
    std::vector<int16_t> out;
    for (size_t i = 0; i < samples; ++i) { v = v * 1664525 + 1013904223; out.push_back(int16_t(uint16_t(v >> 16))); }
    return out;
}

// `whole`: the hunks one after the other, as they must be read.
void check_cd(const std::vector<std::string>& codecs, const std::vector<Hunk>& hunks, const Bytes& whole, bool audio = false) {
    const Folder folder;
    const uint32_t frames = uint32_t(whole.size() / kFrame);
    const Record record = line("CHTR", (audio ? std::string("TRACK:1 TYPE:AUDIO SUBTYPE:RW_RAW FRAMES:") : std::string("TRACK:1 TYPE:MODE1_RAW SUBTYPE:RW_RAW FRAMES:")) + std::to_string(frames));
    std::string error;
    const auto image = chd::Image::open(folder.write("a.chd", packed_image(codecs, hunks, whole.size(), kHunk, kFrame, {record})), &error);
    CHECK_STR(error.c_str(), "");
    if (!image) return;
    uint32_t wrong = 0;
    for (uint32_t n = 0; n < frames; ++n) {
        Bytes sector(2352, 0xEE), subcode(96, 0xEE), expected = slice(whole, size_t(n) * kFrame, 2352);
        if (audio) for (size_t i = 0; i < 2352; i += 2) std::swap(expected[i], expected[i + 1]);
        if (!image->read_frame(n, sector.data()) || sector != expected || !image->read_subcode(n, subcode.data()) || subcode != slice(whole, size_t(n) * kFrame + 2352, 96)) ++wrong;
    }
    CHECK_EQ(wrong, 0u);
}

void check_dvd(const std::vector<std::string>& codecs, const std::vector<Hunk>& hunks, const Bytes& whole) {
    const Folder folder;
    std::string error;
    const auto image = chd::Image::open(folder.write("a.chd", packed_image(codecs, hunks, whole.size(), 4096, 2048, {{"DVD ", {0}}})), &error);
    CHECK_STR(error.c_str(), "");
    if (!image) return;
    uint32_t wrong = 0;
    for (uint32_t n = 0; n < whole.size() / 2048; ++n) {
        Bytes sector(2352, 0xEE), expected = slice(whole, size_t(n) * 2048, 2048);
        expected.resize(2352, 0);
        if (!image->read_frame(n, sector.data()) || sector != expected) ++wrong;
    }
    CHECK_EQ(wrong, 0u);
}

Bytes join(std::initializer_list<Bytes> parts) {
    Bytes b;
    for (const Bytes& p : parts) add(b, p);
    return b;
}

}  // namespace

TEST_CASE(a_cd_in_deflate) {
    const Bytes a = with_subcode(pattern(8, 2352)), b = with_subcode(runs(8 * 2352, 3)), c = with_subcode(pattern(8, 2352)), nothing = deflate_runs(Bytes(768, 0));
    check_cd({"cdzl"}, {packed(0, cd_codec(0, bytes(cd_deflate), nothing), a), packed(0, cd_codec(0, deflate_runs(runs(8 * 2352, 3)), nothing), b), same_as(0), unpacked(b)}, join({a, b, c, b}));
}

TEST_CASE(a_cd_in_lzma) {
    const Bytes a = with_subcode(pattern(8, 2352)), b = with_subcode(runs(8 * 2352, 9)), nothing = deflate_runs(Bytes(768, 0));
    check_cd({"cdlz", "cdzl"}, {packed(1, cd_codec(0, deflate_runs(runs(8 * 2352, 9)), nothing), b), packed(0, cd_codec(0, bytes(cd_lzma), nothing), a), same_as(1), same_as(0)}, join({b, a, a, b}));
}

TEST_CASE(a_cd_in_zstandard) {
    const Bytes a = with_subcode(pattern(8, 2352));
    check_cd({"cdzs"}, {packed(0, cd_codec(0, bytes(cd_zstd), bytes(subcode_zstd)), a), unpacked(a), packed(0, cd_codec(0, bytes(cd_zstd), bytes(subcode_zstd)), a)}, join({a, a, a}));
}

TEST_CASE(a_cd_in_flac) {
    // Silence is a sample for each block; noise is written out whole. The subcode has something in it, so that the place where it begins, right behind the last block, counts.
    std::vector<int16_t> silence(8 * 588 * 2, 0), still(8 * 588 * 2, 0), loud = noise(8 * 588 * 2, 5);
    for (size_t i = 0; i < still.size(); i += 2) { still[i] = -300; still[i + 1] = 12345; }
    Bytes whole;
    std::vector<Hunk> hunks;
    for (const auto* samples : {&silence, &still, &loud}) {
        const Bytes sectors = high_first(*samples);
        Bytes subcode, hunk;
        for (uint32_t f = 0; f < 8; ++f) {
            const Bytes sub(96, uint8_t(f / 3 * 9 + 1));
            add(subcode, sub);
            add(hunk, slice(sectors, size_t(f) * 2352, 2352));
            add(hunk, sub);
        }
        Bytes stored = flac_frames(*samples, 2352);                // the longest block that chdman makes for a CD
        add(stored, deflate_runs(subcode));
        CHECK(stored.size() < kHunk);
        hunks.push_back(packed(2, stored, hunk));
        add(whole, hunk);
    }
    check_cd({"cdlz", "cdzl", "cdfl"}, hunks, whole, true);
}

TEST_CASE(sectors_that_are_made_again) {
    // The image keeps the first, third and last sector of the hunk without the 12 bytes of synchronization and the 276 of correction.
    Bytes sectors, left_out;
    for (uint32_t f = 0; f < 8; ++f) {
        Bytes s = mode1_sector(0, 2, uint8_t(f), uint8_t(0x11 * f));
        CHECK(correction_is_right(s.data()));
        add(sectors, s);
        if (f == 0 || f == 2 || f == 7) { std::memset(&s[0], 0, 12); std::memset(&s[2076], 0, 276); }
        add(left_out, s);
    }
    const Bytes hunk = with_subcode(sectors);
    check_cd({"cdzl"}, {packed(0, cd_codec(0x85, deflate_runs(left_out), deflate_runs(Bytes(768, 0))), hunk)}, hunk);
}

TEST_CASE(a_dvd_in_each) {
    const Bytes a = pattern(2, 2048), b = runs(4096, 40);
    check_dvd({"zlib"}, {packed(0, bytes(dvd_deflate), a), packed(0, deflate_runs(b), b), same_as(0)}, join({a, b, a}));
    check_dvd({"lzma"}, {packed(0, bytes(dvd_lzma), a), unpacked(b), packed(0, bytes(dvd_lzma), a)}, join({a, b, a}));
    check_dvd({"zstd"}, {packed(0, bytes(dvd_zstd), a), unpacked(b), packed(0, bytes(dvd_zstd), a)}, join({a, b, a}));

    // MAME's own Huffman codec, for bytes of which most are 0.
    Bytes sparse(4096, 0);
    for (size_t i = 0; i < sparse.size(); i += 5) sparse[i] = uint8_t(i / 5);
    CHECK(huffman(sparse).size() < 4096);
    check_dvd({"lzma", "zlib", "huff", "flac"}, {packed(2, huffman(sparse), sparse), packed(1, deflate_runs(b), b), packed(0, bytes(dvd_lzma), a)}, join({sparse, b, a}));

    // FLAC for data: whichever byte order makes the better samples, said by a letter before the stream. The longest block is 1024 samples.
    const std::vector<int16_t> still(2048, 0x1234), other(2048, -2);
    Bytes low{'L'}, high{'B'}, low_whole;
    add(low, flac_frames(still, 1024));
    add(high, flac_frames(other, 1024));
    for (size_t i = 0; i < 2048; ++i) { low_whole.push_back(0x34); low_whole.push_back(0x12); }
    check_dvd({"lzma", "zlib", "huff", "flac"}, {packed(3, low, low_whole), packed(3, high, high_first(other))}, join({low_whole, high_first(other)}));
}

TEST_MAIN_BEGIN
    RUN(a_cd_in_deflate);
    RUN(a_cd_in_lzma);
    RUN(a_cd_in_zstandard);
    RUN(a_cd_in_flac);
    RUN(sectors_that_are_made_again);
    RUN(a_dvd_in_each);
TEST_MAIN_END
