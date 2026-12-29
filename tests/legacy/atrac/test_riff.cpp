// Headers of .at3 files of both kinds, whole and cut short, with what they say about length, start and loops; and the two bytes of other containers.
#include "nue_legacy/atrac/atrac.hpp"
#include "nue_test.h"
#include <initializer_list>
#include <span>
#include <string>
#include <vector>

using namespace nue::legacy::atrac;

namespace {
using Bytes = std::vector<uint8_t>;
void put16(Bytes& out, uint32_t value) { out.push_back(static_cast<uint8_t>(value)), out.push_back(static_cast<uint8_t>(value >> 8)); }
void put32(Bytes& out, uint32_t value) { put16(out, value & 0xFFFF), put16(out, value >> 16); }
Bytes words(std::initializer_list<uint32_t> values) {
    Bytes out;
    for (uint32_t value : values) put32(out, value);
    return out;
}
struct Chunk { const char* name; Bytes bytes; uint32_t said = 0; /* 0: as many as there are */ };
Bytes riff(const std::vector<Chunk>& chunks) {
    Bytes out = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E'};
    for (const Chunk& chunk : chunks) {
        out.insert(out.end(), chunk.name, chunk.name + 4);
        put32(out, chunk.said != 0 ? chunk.said : static_cast<uint32_t>(chunk.bytes.size()));
        out.insert(out.end(), chunk.bytes.begin(), chunk.bytes.end());
        if (chunk.bytes.size() % 2 != 0) out.push_back(0);
    }
    return out;
}
Bytes format_atrac3(uint32_t channels, uint32_t frame, bool joint) {
    Bytes out;
    put16(out, 0x0270), put16(out, channels), put32(out, 44100), put32(out, 44100 * frame / 1024), put16(out, frame), put16(out, 0);
    put16(out, 14), put16(out, 1), put32(out, 0x800 * channels), put16(out, joint), put16(out, joint), put16(out, 1), put16(out, 0);
    return out;
}
Bytes format_plus(uint32_t channels, uint32_t frame, uint32_t rate = 48000) {
    Bytes out;
    put16(out, 0xFFFE), put16(out, channels), put32(out, rate), put32(out, rate * frame / 2048), put16(out, frame), put16(out, 0);
    put16(out, 34), put16(out, 2048), put32(out, 3);
    for (uint8_t byte : {0xBF, 0xAA, 0x23, 0xE9, 0x58, 0xCB, 0x71, 0x44, 0xA1, 0x19, 0xFF, 0xFA, 0x01, 0xE4, 0xCE, 0x62}) out.push_back(byte);
    put16(out, 1), put16(out, 0x2800 | (frame / 8 - 1));
    put32(out, 0), put32(out, 0);
    return out;
}
Bytes sampler(std::initializer_list<File::Loop> loops) {
    Bytes out = words({0, 0, 22675, 60, 0, 0, 0, static_cast<uint32_t>(loops.size()), 0});
    uint32_t number = 0;
    for (const File::Loop& loop : loops)
        for (uint32_t value : {number++, 0u, loop.begin, loop.end, 0u, loop.count}) put32(out, value);
    return out;
}

TEST_CASE(atrac3_files) {
    const Bytes file = riff({{"fmt ", format_atrac3(2, 384, false)}, {"fact", words({100000, 1024})}, {"data", Bytes(384 * 3)}});
    File out;
    std::string error;
    CHECK(parse_at3(file, out, &error));
    CHECK(error.empty());
    CHECK(out.stream.codec == Codec::Atrac3);
    CHECK_EQ(out.stream.channels, 2u);
    CHECK_EQ(out.stream.rate, 44100u);
    CHECK_EQ(out.stream.frame_bytes, 384u);
    CHECK(!out.stream.joint_stereo);
    CHECK_EQ(out.samples, 100000u);
    CHECK_EQ(out.delay, 1024u + 69u);
    CHECK(out.loops.empty());
    CHECK_EQ(out.data, file.size() - 384 * 3);
    CHECK_EQ(out.data_bytes, 384u * 3);

    CHECK(parse_at3(riff({{"fmt ", format_atrac3(2, 192, true)}, {"data", Bytes(192)}}), out));
    CHECK(out.stream.joint_stereo);
    CHECK_EQ(out.samples, 0u);                          // nobody said
    CHECK_EQ(out.delay, 69u);
    CHECK(Decoder::create(out.stream) != nullptr);
}

TEST_CASE(atrac3plus_files) {
    File out;
    const Bytes file = riff({{"fmt ", format_plus(6, 1024)}, {"fact", words({2000000, 2048, 2048 + 184})}, {"data", Bytes(4096)}});
    CHECK(parse_at3(file, out));
    CHECK(out.stream.codec == Codec::Atrac3plus);
    CHECK_EQ(out.stream.channels, 6u);
    CHECK_EQ(out.stream.rate, 48000u);
    CHECK_EQ(out.stream.frame_bytes, 1024u);
    CHECK_EQ(out.samples, 2000000u);
    CHECK_EQ(out.delay, 2048u + 368u);
    CHECK_EQ(out.data_bytes, 4096u);
    CHECK(Decoder::create(out.stream) != nullptr);
}

TEST_CASE(loops) {
    File out;
    // Counted in the file from its very first sample; in `out` from the first one of the sound.
    CHECK(parse_at3(riff({{"fmt ", format_plus(2, 744)}, {"fact", words({50000, 2048, 2232})}, {"smpl", sampler({{2232, 52231, 0}, {12232, 22231, 3}})}, {"data", Bytes(744)}}), out));
    CHECK_EQ(out.loops.size(), size_t{2});
    CHECK_EQ(out.loops[0].begin, 0u);
    CHECK_EQ(out.loops[0].end, 49999u);
    CHECK_EQ(out.loops[0].count, 0u);
    CHECK_EQ(out.loops[1].begin, 10000u);
    CHECK_EQ(out.loops[1].end, 19999u);
    CHECK_EQ(out.loops[1].count, 3u);
    // `fact` with two numbers, and after the loops.
    CHECK(parse_at3(riff({{"fmt ", format_atrac3(2, 384, false)}, {"smpl", sampler({{1000, 9023, 0}})}, {"fact", words({8000, 1024})}, {"data", Bytes(384)}}), out));
    CHECK_EQ(out.loops.size(), size_t{1});
    CHECK_EQ(out.loops[0].begin, 0u);                   // before the sound: from its beginning
    CHECK_EQ(out.loops[0].end, 7999u);

    std::string error;
    CHECK(!parse_at3(riff({{"fmt ", format_plus(2, 744)}, {"smpl", sampler({{500, 400, 0}})}, {"data", Bytes(744)}}), out, &error));
    CHECK(error.find("ends before it begins") != std::string::npos);
    Bytes many = sampler({{0, 1, 0}});
    many[28] = 200;                                     // more than there is room for
    CHECK(!parse_at3(riff({{"fmt ", format_plus(2, 744)}, {"smpl", many}, {"data", Bytes(744)}}), out, &error));
    CHECK(error.find("200") != std::string::npos);
}

TEST_CASE(only_the_beginning) {
    // The data chunk says how much there is, not how much was given.
    Bytes file = riff({{"fmt ", format_plus(2, 744)}, {"LIST", Bytes(5, 'x')}, {"fact", words({50000, 2048, 2232})}, {"data", Bytes(100), 5000000}});
    File out;
    CHECK(parse_at3(file, out));
    CHECK_EQ(out.data, file.size() - 100);
    CHECK_EQ(out.data_bytes, 5000000u);
    CHECK_EQ(out.delay, 2048u + 368u);
    file.resize(file.size() - 100);                     // not one byte of a frame
    CHECK(parse_at3(file, out));
    CHECK_EQ(out.data, file.size());
    // Cut anywhere before, it is not enough, and says so.
    for (size_t bytes = 0; bytes < file.size(); ++bytes) {
        std::string error;
        CHECK(!parse_at3(std::span<const uint8_t>(file).first(bytes), out, &error));
        CHECK(error.rfind("at3: ", 0) == 0);
    }
}

TEST_CASE(other_files) {
    File out;
    std::string error;
    CHECK(!parse_at3(Bytes(100), out, &error));
    CHECK_STR(error.c_str(), "at3: not a RIFF file");
    CHECK(!parse_at3(Bytes(100), out));                 // nobody wants to know why
    Bytes pcm;
    put16(pcm, 1), put16(pcm, 2), put32(pcm, 44100), put32(pcm, 176400), put16(pcm, 4), put16(pcm, 16);
    CHECK(!parse_at3(riff({{"fmt ", pcm}, {"data", Bytes(4)}}), out, &error));
    CHECK(error.find("format 1") != std::string::npos);
    Bytes other_guid = format_plus(2, 744);
    other_guid[24] = 1;
    CHECK(!parse_at3(riff({{"fmt ", other_guid}, {"data", Bytes(4)}}), out, &error));
    CHECK(!parse_at3(riff({{"fmt ", format_plus(5, 744)}, {"data", Bytes(4)}}), out, &error));
    CHECK(!parse_at3(riff({{"fmt ", format_atrac3(3, 384, false)}, {"data", Bytes(4)}}), out, &error));
    CHECK(!parse_at3(riff({{"fmt ", format_plus(2, 0)}, {"data", Bytes(4)}}), out, &error));
    CHECK(!parse_at3(riff({{"fmt ", format_plus(2, 744, 0)}, {"data", Bytes(4)}}), out, &error));
    CHECK(!parse_at3(riff({{"data", Bytes(4)}}), out, &error));
    CHECK(!parse_at3(riff({{"fmt ", Bytes(10)}, {"data", Bytes(4)}}), out, &error));
}

TEST_CASE(two_bytes) {
    Stream out;
    CHECK(parse_parameters(0x285C, out));               // 44100 Hz, a pair, frames of 744 bytes
    CHECK(out.codec == Codec::Atrac3plus);
    CHECK_EQ(out.rate, 44100u);
    CHECK_EQ(out.channels, 2u);
    CHECK_EQ(out.frame_bytes, 744u);
    CHECK(parse_parameters(0x5CFF, out));               // 48000 Hz, channel code 7: eight, frames of 2048 bytes
    CHECK_EQ(out.rate, 48000u);
    CHECK_EQ(out.channels, 8u);
    CHECK_EQ(out.frame_bytes, 2048u);
    CHECK(parse_parameters(0x1400, out));               // 32000 Hz, code 5: six
    CHECK_EQ(out.rate, 32000u);
    CHECK_EQ(out.channels, 6u);
    CHECK_EQ(out.frame_bytes, 8u);
    CHECK(!parse_parameters(0x205C, out));              // no channels
    CHECK(!parse_parameters(0x685C, out));              // no such rate
}
}  // namespace

TEST_MAIN_BEGIN
RUN(atrac3_files);
RUN(atrac3plus_files);
RUN(loops);
RUN(only_the_beginning);
RUN(other_files);
RUN(two_bytes);
TEST_MAIN_END
