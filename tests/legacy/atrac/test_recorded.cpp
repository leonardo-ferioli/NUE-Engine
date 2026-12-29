// Frames with every choice the two codecs have, and the sound that another reading of the format gives for them: see the heads of the .inc files.
#include "nue_test.h"
#include "recorded.hpp"
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
void run(Codec codec, std::span<const RecordedStream> streams, const char* const* frame, const float (*sound)[10]) {
    const uint32_t length = frame_samples(codec);
    for (const RecordedStream& recorded : streams) {
        Stream stream;
        stream.codec = codec;
        stream.channels = recorded.channels;
        stream.joint_stereo = recorded.joint_stereo;
        stream.frame_bytes = recorded.frame_bytes;
        const auto decoder = Decoder::create(stream);
        CHECK(decoder != nullptr);
        std::vector<float> out(size_t{length} * recorded.channels);
        std::vector<double> peak_before(recorded.channels, 0.0);
        double worst = 0;
        for (uint32_t number = 0; number < recorded.frames; ++number, ++frame) {
            CHECK(decoder->decode(from_base64(*frame), out));
            for (uint32_t ch = 0; ch < recorded.channels; ++ch, ++sound) {
                const float* wanted = *sound;
                double power = 0, peak = 0;
                for (uint32_t i = 0; i < length; ++i) {
                    const double sample = static_cast<double>(out[size_t{i} * recorded.channels + ch]);
                    power += sample * sample;
                    peak = std::max(peak, std::abs(sample));
                }
                // The second half of every transform waits for the next frame, so that its rounding counts there too.
                const double loudest = static_cast<double>(wanted[1]) + peak_before[ch] + 1e-6;
                double off = std::max(std::abs(std::sqrt(power / length) - static_cast<double>(wanted[0])), std::abs(peak - static_cast<double>(wanted[1])));
                for (uint32_t i = 0; i < 8; ++i)
                    off = std::max(off, std::abs(static_cast<double>(out[size_t{(61 + 251 * i) % length} * recorded.channels + ch]) - static_cast<double>(wanted[2 + i])));
                if (off > 1e-4 * loudest) std::printf("  frame %u, channel %u: off by %g of %g\n", number, ch, off, loudest);
                CHECK(off <= 1e-4 * loudest);
                worst = std::max(worst, off / loudest);
                peak_before[ch] = static_cast<double>(wanted[1]);
            }
        }
        std::printf("  %u channels%s: %u frames, off by %.1e at most\n", recorded.channels, recorded.joint_stereo ? " (joint)" : "", recorded.frames, worst);
    }
}

TEST_CASE(recorded_atrac3plus) { run(Codec::Atrac3plus, kPlusStreams, kPlusFrames, kPlusSound); }
TEST_CASE(recorded_atrac3) { run(Codec::Atrac3, kThreeStreams, kThreeFrames, kThreeSound); }
}  // namespace

TEST_MAIN_BEGIN
RUN(recorded_atrac3plus);
RUN(recorded_atrac3);
TEST_MAIN_END
