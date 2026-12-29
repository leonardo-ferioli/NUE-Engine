// The whole decoder of ATRAC3 against sounds that the small encoder of these tests made: one channel, two apart, and joint stereo with every matrix and weight.
#include "atrac3/joint_stereo.hpp"
#include "nue_test.h"
#include "three_encoder.hpp"
#include <memory>

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
std::unique_ptr<Decoder> three_decoder(uint32_t channels, uint32_t frame_bytes, bool joint = false) {
    Stream stream;
    stream.codec = Codec::Atrac3;
    stream.channels = channels;
    stream.frame_bytes = frame_bytes;
    stream.joint_stereo = joint;
    return Decoder::create(stream);
}
bool silent(const std::vector<float>& samples) {
    return std::all_of(samples.begin(), samples.end(), [](float sample) { return sample == 0.0f; });
}
// The units of one channel, frame by frame.
std::vector<ThreeUnit> units_of(const Sound& sound, size_t count, Dice* dice = nullptr) {
    const ThreeBands bands = split_in_four(sound);
    std::vector<ThreeUnit> out(count);
    ThreeUnit before;
    for (size_t frame = 0; frame < count; ++frame) {
        for (uint32_t band = 0; dice != nullptr && band < 4; ++band) {
            GainCurve& curve = out[frame].gain[band];
            curve.points = dice->below(5);
            for (uint32_t i = 0; i < curve.points; ++i) {
                curve.level[i] = static_cast<uint8_t>(3 + (i + band) % 3);
                curve.place[i] = static_cast<uint8_t>(4 * i + dice->below(4));
            }
        }
        three_encode(bands, frame, before, out[frame]);
        before = out[frame];
    }
    return out;
}

TEST_CASE(silence) {
    for (uint32_t channels = 1; channels < 3; ++channels) {
        for (uint32_t joint = 0; joint < channels; ++joint) {
            ThreeUnit unit;
            unit.zones = 1;
            const auto frame = joint != 0 ? three_joint_frame(unit, unit, {}, 200) : three_frame(std::vector<ThreeUnit>(channels, unit), 200);
            CHECK_EQ(frame.size(), size_t{200});
            const auto decoder = three_decoder(channels, 200, joint != 0);
            const Played played = play(*decoder, channels, 1024, {frame, frame, frame});
            CHECK(played.right);
            for (const auto& channel : played.channel) CHECK(silent(channel));
        }
    }
}

TEST_CASE(channels_apart) {
    constexpr size_t kFrames = 10;
    constexpr uint32_t kBytes = 3000;                   // no encoder makes frames this large; here every line has the finest steps
    const std::vector<Sound> sounds = {sine(1024 * kFrames, 0.0371, 0.5), noise(1024 * kFrames, 0.3, 41), sine(1024 * kFrames, 0.21, 0.8, 0.3)};
    std::vector<std::vector<ThreeUnit>> units;
    for (const Sound& sound : sounds) units.push_back(units_of(sound, kFrames));
    for (size_t i = 0; i < sounds.size(); ++i) {
        std::vector<std::vector<uint8_t>> one, two;
        const size_t other = (i + 1) % sounds.size();
        for (size_t frame = 0; frame < kFrames; ++frame) {
            one.push_back(three_frame({units[i][frame]}, kBytes));
            two.push_back(three_frame({units[i][frame], units[other][frame]}, 2 * kBytes));
            CHECK_EQ(one.back().size(), size_t{kBytes});
            CHECK_EQ(two.back().size(), size_t{2 * kBytes});
        }
        const auto mono = three_decoder(1, kBytes), stereo = three_decoder(2, 2 * kBytes);
        const Played first = play(*mono, 1, 1024, one), both = play(*stereo, 2, 1024, two);
        CHECK(first.right && both.right);
        const double back = nearness(sounds[i], first.channel[0], kThreeLate, 0);
        std::printf("  %.1f dB\n", back);
        CHECK(back > 22);
        CHECK(both.channel[0] == first.channel[0]);
        CHECK(nearness(sounds[other], both.channel[1], kThreeLate, 0) > 22);
    }
}

TEST_CASE(gain_control) {
    constexpr size_t kFrames = 14;
    constexpr uint32_t kBytes = 3000;
    Dice dice(42);
    Sound sound = noise(1024 * kFrames, 0.004, 43);
    for (size_t i = 9000; i < 11000; ++i) sound[i] *= 60;
    std::vector<std::vector<uint8_t>> frames;
    for (const ThreeUnit& unit : units_of(sound, kFrames, &dice)) frames.push_back(three_frame({unit}, kBytes));
    const auto decoder = three_decoder(1, kBytes);
    const Played played = play(*decoder, 1, 1024, frames);
    CHECK(played.right);
    const double back = nearness(sound, played.channel[0], kThreeLate, 0);
    std::printf("  %.1f dB\n", back);
    CHECK(back > 12);
}

// Joint stereo. What the encoder of a matrix sends for a left and a right: see `kMatrix` in joint_stereo.cpp; here the other way round.
struct Sent { Sound one, two; };
Sent mix(const Sound& left, const Sound& right, uint32_t matrix) {
    Sent out{left, right};
    for (size_t i = 0; i < left.size(); ++i) {
        const double middle = (left[i] + right[i]) / 2;
        out.one[i] = middle;
        out.two[i] = matrix == 0 ? left[i] / 2 : matrix == 1 ? -right[i] / 2 : (left[i] - right[i]) / 2;
    }
    return out;
}

TEST_CASE(joint_stereo) {
    constexpr size_t kFrames = 9;
    constexpr uint32_t kBytes = 6000;
    const Sound left = noise(1024 * kFrames, 0.2, 44), right = sine(1024 * kFrames, 0.0371, 0.3);
    for (uint32_t matrix = 0; matrix < 4; ++matrix) {
        const Sent sent = mix(left, right, matrix);
        const auto one = units_of(sent.one, kFrames), two = units_of(sent.two, kFrames);
        ThreeStereo stereo;
        stereo.matrix.fill(matrix);
        std::vector<std::vector<uint8_t>> frames;
        for (size_t frame = 0; frame < kFrames; ++frame) {
            frames.push_back(three_joint_frame(one[frame], two[frame], stereo, kBytes));
            CHECK_EQ(frames.back().size(), size_t{kBytes});
        }
        const auto decoder = three_decoder(2, kBytes, true);
        const Played played = play(*decoder, 2, 1024, frames);
        CHECK(played.right);
        // A mix counts from the third frame on: it is told one ahead, and goes over from the one before.
        const double back[2] = {nearness(left, played.channel[0], kThreeLate, 4096), nearness(right, played.channel[1], kThreeLate, 4096)};
        std::printf("  matrix %u: %.1f and %.1f dB\n", matrix, back[0], back[1]);
        CHECK(back[0] > 16);
        CHECK(back[1] > 16);
    }
}

TEST_CASE(mixing) {
    // Constant bands go in; the mix of every frame counts one frame later, and takes 8 samples to go over.
    Dice dice(45);
    three::JointStereo joint;
    std::array<uint32_t, 4> before{3, 3, 3, 3}, now{3, 3, 3, 3}, next{3, 3, 3, 3};
    uint32_t weight_before = 7, weight_now = 7, weight_next = 7;
    bool side_before = false, side_now = false, side_next = false;
    const auto left_of = [](uint32_t matrix, double a, double b) { return matrix == 0 ? 2 * b : matrix == 1 ? 2 * a + 2 * b : a + b; };
    const auto part_of = [](uint32_t weight, bool side, bool first) {
        const double low = weight / 7.0, high = std::sqrt(2 - low * low);
        return weight == 7 ? 1 : side == first ? high : low;
    };
    double worst = 0;
    for (uint32_t frame = 0; frame < 200; ++frame) {
        before = now, now = next;
        weight_before = weight_now, weight_now = weight_next;
        side_before = side_now, side_now = side_next;
        BitWriter bits;
        side_next = dice.below(2) != 0;
        weight_next = dice.below(3) == 0 ? 7 : dice.below(7);
        bits.flag(side_next);
        bits.put(weight_next, 3);
        for (uint32_t& matrix : next) {
            matrix = dice.below(4);
            bits.put(matrix, 2);
        }
        const auto bytes = bits.bytes();
        BitReader in(bytes);
        joint.read(in);
        CHECK_EQ(in.left(), size_t{4});
        std::vector<float> one(1024, 0.5f), two(1024, 0.125f);
        joint.run(one.data(), two.data());
        for (uint32_t band = 0; band < 4; ++band) {
            for (uint32_t i : {0u, 8u, 100u, 255u}) {
                if (i == 0 && (before[band] == 2 || now[band] == 2)) continue;  // on its way, matrix 2 is another than once there; the recorded frames have it
                const uint32_t matrix = i == 0 ? before[band] : now[band];
                double left = left_of(matrix, 0.5, 0.125), right = 1.0 - left;
                if (band != 0) {
                    left *= part_of(i == 0 ? weight_before : weight_now, i == 0 ? side_before : side_now, true);
                    right *= part_of(i == 0 ? weight_before : weight_now, i == 0 ? side_before : side_now, false);
                }
                worst = std::max({worst, std::abs(left - static_cast<double>(one[band * 256 + i])), std::abs(right - static_cast<double>(two[band * 256 + i]))});
            }
        }
    }
    CHECK_NEAR(worst, 0, 1e-6);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(silence);
RUN(channels_apart);
RUN(gain_control);
RUN(joint_stereo);
RUN(mixing);
TEST_MAIN_END
