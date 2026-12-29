// The recorded frames as .at3 files through FFmpeg, if the machine has the program `ffmpeg`: the same samples have to come out of both decoders. Without it this test is skipped.
#include "nue_test.h"
#include "recorded.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
#ifdef _WIN32
constexpr const char* kNowhere = " > NUL 2>&1";
#else
constexpr const char* kNowhere = " > /dev/null 2>&1";
#endif
bool has_ffmpeg() { return std::system((std::string("ffmpeg -version") + kNowhere).c_str()) == 0; }

void put(std::vector<uint8_t>& out, uint32_t value, uint32_t bytes) {
    for (uint32_t i = 0; i < bytes; ++i) out.push_back(static_cast<uint8_t>(value >> (8 * i)));
}
void put(std::vector<uint8_t>& out, const char* name) { out.insert(out.end(), name, name + 4); }

std::vector<uint8_t> file_of(const Stream& stream, const std::vector<uint8_t>& data) {
    const bool is_plus = stream.codec == Codec::Atrac3plus;
    const uint32_t bytes_per_second = stream.rate * stream.frame_bytes / frame_samples(stream.codec);
    std::vector<uint8_t> format;
    put(format, is_plus ? 0xFFFE : 0x0270, 2), put(format, stream.channels, 2), put(format, stream.rate, 4), put(format, bytes_per_second, 4);
    put(format, stream.frame_bytes, 2), put(format, 0, 2);
    if (is_plus) {
        constexpr uint32_t masks[9] = {0, 4, 3, 7, 0x107, 0, 0x3F, 0x13F, 0x63F};
        put(format, 34, 2), put(format, 2048, 2), put(format, masks[stream.channels], 4);
        for (uint32_t byte : {0xBF, 0xAA, 0x23, 0xE9, 0x58, 0xCB, 0x71, 0x44, 0xA1, 0x19, 0xFF, 0xFA, 0x01, 0xE4, 0xCE, 0x62}) put(format, byte, 1);
        put(format, 1, 2), put(format, 0, 4), put(format, 0, 4), put(format, 0, 2);
    } else {
        put(format, 14, 2), put(format, 1, 2), put(format, 0x800 * stream.channels, 4);
        put(format, stream.joint_stereo, 2), put(format, stream.joint_stereo, 2), put(format, 1, 2), put(format, 0, 2);
    }
    std::vector<uint8_t> out;
    put(out, "RIFF"), put(out, static_cast<uint32_t>(20 + format.size() + data.size()), 4), put(out, "WAVE");
    put(out, "fmt "), put(out, static_cast<uint32_t>(format.size()), 4), out.insert(out.end(), format.begin(), format.end());
    put(out, "data"), put(out, static_cast<uint32_t>(data.size()), 4), out.insert(out.end(), data.begin(), data.end());
    return out;
}

std::vector<float> through_ffmpeg(const std::vector<uint8_t>& file) {
    const std::string in = "nue_test_legacy_atrac.at3", raw = "nue_test_legacy_atrac.raw";
    if (std::FILE* to = std::fopen(in.c_str(), "wb")) {
        std::fwrite(file.data(), 1, file.size(), to);
        std::fclose(to);
    }
    CHECK_EQ(std::system(("ffmpeg -v error -y -i " + in + " -f f32le " + raw).c_str()), 0);
    std::vector<float> out;
    if (std::FILE* from = std::fopen(raw.c_str(), "rb")) {
        float part[1024];
        while (const size_t count = std::fread(part, sizeof(float), 1024, from)) out.insert(out.end(), part, part + count);
        std::fclose(from);
    }
    std::remove(in.c_str());
    std::remove(raw.c_str());
    return out;
}

void run(Codec codec, std::span<const RecordedStream> streams, const char* const* frame) {
    for (const RecordedStream& recorded : streams) {
        std::vector<std::vector<uint8_t>> frames;
        size_t longest = 0;
        for (uint32_t i = 0; i < recorded.frames; ++i) {
            frames.push_back(from_base64(*frame++));
            longest = std::max(longest, frames.back().size());
        }
        Stream stream;
        stream.codec = codec;
        stream.channels = recorded.channels;
        stream.joint_stereo = recorded.joint_stereo;
        stream.frame_bytes = static_cast<uint32_t>((longest + 7) / 8 * 8);
        const auto decoder = Decoder::create(stream);
        std::vector<uint8_t> data;
        std::vector<float> mine, part(size_t{frame_samples(codec)} * stream.channels);
        for (auto& bytes : frames) {
            bytes.resize(stream.frame_bytes);
            CHECK(decoder->decode(bytes, part));
            mine.insert(mine.end(), part.begin(), part.end());
            data.insert(data.end(), bytes.begin(), bytes.end());
        }
        const std::vector<float> other = through_ffmpeg(file_of(stream, data));
        CHECK(!other.empty() && other.size() <= mine.size());
        if (other.empty() || other.size() > mine.size()) continue;
        // FFmpeg may drop samples at the start: whatever is missing.
        double least = 1e30;
        for (const size_t dropped : {size_t{0}, mine.size() - other.size()}) {
            double worst = 0;
            for (size_t i = 0; i < other.size(); ++i) worst = std::max(worst, std::abs(static_cast<double>(other[i]) - static_cast<double>(mine[i + dropped])));
            least = std::min(least, worst);
        }
        float peak = 0;
        for (float sample : mine) peak = std::max(peak, std::abs(sample));
        std::printf("  %u channels: %zu of %zu samples, off by %g at a peak of %g\n", stream.channels, other.size(), mine.size(), least, static_cast<double>(peak));
        CHECK(least <= 1e-4 * static_cast<double>(peak));
    }
}

TEST_CASE(both_decoders_agree) {
    run(Codec::Atrac3plus, kPlusStreams, kPlusFrames);
    run(Codec::Atrac3, kThreeStreams, kThreeFrames);
}
}  // namespace

TEST_MAIN_BEGIN
if (!has_ffmpeg()) {
    std::printf("no ffmpeg here: skipped\n");
    return 77;
}
RUN(both_decoders_agree);
TEST_MAIN_END
