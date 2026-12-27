// A program with this module and NUE's audio module has dr_flac twice, in two versions, and one zlib. That it links, and that each decodes the same samples with its own, is what this test shows. The audio module also
// compares the checksums of the frames, which libchdr leaves to the hunk's.
#include "chd_writer.hpp"

#include "nue/audio_codec.h"
#include "nue_legacy/chd/chd.hpp"

namespace chd = nue::legacy::chd;
using namespace chd_test;

TEST_CASE(the_same_samples_from_both) {
    constexpr uint32_t kFrames = 8 * 588;                          // stereo samples: one hunk
    std::vector<int16_t> samples;
    for (uint32_t i = 0; i < kFrames; ++i) { samples.push_back(int16_t(uint16_t(i * 13))); samples.push_back(i < 2352 ? int16_t(-5) : int16_t(uint16_t(i * i))); }
    const Bytes frames = flac_frames(samples, 2352);

    HighFirst file;
    for (const char c : std::string("fLaC")) file.bits(uint8_t(c), 8);
    file.bits(0x80, 8);                                            // the only record: what the stream is
    file.bits(34, 24);
    file.bits(2352, 16);                                           // the shortest and the longest block
    file.bits(2352, 16);
    file.bits(0, 24);
    file.bits(0, 24);
    file.bits(44100, 20);
    file.bits(1, 3);                                               // two channels
    file.bits(15, 5);                                              // 16 bits
    file.bits(0, 4);
    file.bits(kFrames, 32);
    for (int i = 0; i < 4; ++i) file.bits(0, 32);
    Bytes flac = file.bytes;
    add(flac, frames);
    nue_adec decoder{};
    CHECK_EQ(int(nue_adec_open_memory(flac.data(), flac.size(), &decoder)), int(NUE_OK));
    if (!decoder) return;
    std::vector<int16_t> heard(samples.size() + 2, 0);
    uint32_t got = 0;
    CHECK_EQ(int(nue_adec_read_s16(decoder, heard.data(), kFrames + 1, &got)), int(NUE_OK));
    nue_adec_destroy(decoder);
    CHECK_EQ(got, kFrames);
    heard.resize(samples.size());
    CHECK(heard == samples);

    Bytes hunk;
    for (size_t i = 0; i < samples.size(); ++i) {
        hunk.push_back(uint8_t(uint16_t(samples[i]) >> 8));
        hunk.push_back(uint8_t(samples[i]));
        if (i % 1176 == 1175) hunk.resize(hunk.size() + 96, 0);
    }
    Bytes stored = frames;
    add(stored, deflate_runs(Bytes(768, 0)));
    const Folder folder;
    std::string error;
    const auto image = chd::Image::open(folder.write("a.chd", packed_image({"cdfl"}, {packed(0, stored, hunk)}, hunk.size(), kHunk, kFrame, {line("CHTR", "TRACK:1 TYPE:AUDIO SUBTYPE:NONE FRAMES:8")})), &error);
    CHECK_STR(error.c_str(), "");
    if (!image) return;
    for (uint32_t n = 0; n < 8; ++n) {
        Bytes out(2352, 0);
        CHECK(image->read_frame(n, out.data()));
        for (uint32_t i = 0; i < 1176; ++i) if (int16_t(uint16_t(out[i * 2] | out[i * 2 + 1] << 8)) != samples[size_t(n) * 1176 + i]) { CHECK(!"another sample"); break; }
    }
}

TEST_MAIN_BEGIN
    RUN(the_same_samples_from_both);
TEST_MAIN_END
