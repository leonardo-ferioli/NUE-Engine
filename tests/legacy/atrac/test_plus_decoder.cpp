// The whole decoder of ATRAC3plus against sounds that the small encoder of these tests made: silence, a tone, noise, gain control, pairs, and where each channel comes out.
#include "nue_test.h"
#include "plus_stream.hpp"
#include <functional>
#include <string>

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
bool silent(const std::vector<float>& samples) {
    return std::all_of(samples.begin(), samples.end(), [](float sample) { return sample == 0.0f; });
}

TEST_CASE(who_can_be_decoded) {
    std::string error;
    for (uint32_t channels = 0; channels < 12; ++channels) {
        Stream stream;
        stream.channels = channels;
        const bool possible = channels >= 1 && channels <= 8 && channels != 5;
        error.clear();
        CHECK_EQ(Decoder::create(stream, &error) != nullptr, possible);
        CHECK_EQ(error.empty(), possible);
        stream.codec = Codec::Atrac3;
        CHECK_EQ(Decoder::create(stream) != nullptr, channels == 1 || channels == 2);
    }
}

TEST_CASE(silence) {
    for (uint32_t channels = 1; channels < 3; ++channels) {
        for (uint32_t zones : {1u, 32u}) {
            const auto decoder = plus_decoder(channels);
            const auto block = empty_block(channels, zones);
            std::vector<std::vector<uint8_t>> frames;
            for (uint32_t i = 0; i < 3; ++i) {
                FrameWriter writer;
                CHECK(writer.add(*block));
                frames.push_back(writer.done());
            }
            const Played played = play(*decoder, channels, 2048, frames);
            CHECK(played.right);
            for (const auto& channel : played.channel) CHECK(silent(channel));
        }
    }
}

TEST_CASE(a_tone_and_noise) {
    constexpr size_t kFrames = 7;
    const std::vector<Sound> sounds = {sine(2048 * kFrames, 0.0371, 0.5), noise(2048 * kFrames, 0.3, 21), sine(2048 * kFrames, 1000.0 / 44100, 0.9, 0.2)};
    for (const Sound& sound : sounds) {
        const Frames frames = plus_frames({sound}, {1}, kFrames);
        CHECK(frames.right);
        const auto decoder = plus_decoder(1);
        const Played played = play(*decoder, 1, 2048, frames.frame);
        CHECK(played.right);
        const double back = nearness(sound, played.channel[0], kPlusLate, 0);
        std::printf("  %.1f dB, frames of up to %zu bytes\n", back, longest(frames.frame));
        CHECK(back > 22);
    }
}

TEST_CASE(gain_control_and_windows) {
    // An attack in the middle, curves that follow it in some bands and any curves in the others, and any windows.
    constexpr size_t kFrames = 8;
    Sound sound = noise(2048 * kFrames, 0.004, 22);
    for (size_t i = 9000; i < 11000; ++i) sound[i] *= 60;
    Dice dice(23);
    const auto shape = [&](size_t, size_t, plus::Channel& own) {
        for (uint32_t band = 0; band < 16; ++band) {
            own.steep[band] = dice.below(2) != 0;
            GainCurve& curve = own.gain[band];
            curve.points = dice.below(5);
            for (uint32_t i = 0; i < curve.points; ++i) {
                curve.level[i] = static_cast<uint8_t>(5 + (i + band) % 3);
                curve.place[i] = static_cast<uint8_t>(4 * i + dice.below(4));
            }
        }
    };
    const Frames frames = plus_frames({sound}, {1}, kFrames, shape);
    CHECK(frames.right);
    const auto decoder = plus_decoder(1);
    const Played played = play(*decoder, 1, 2048, frames.frame);
    CHECK(played.right);
    const double back = nearness(sound, played.channel[0], kPlusLate, 0);
    std::printf("  %.1f dB\n", back);
    CHECK(back > 12);
}

TEST_CASE(every_layout_of_channels) {
    // Which place in the output each channel of the bitstream has: front left, front right, centre, low frequencies, back left, back right, and what is left.
    struct Layout { std::vector<uint32_t> blocks, place; };
    const std::vector<Layout> layouts = {
        {{1}, {0}}, {{2}, {0, 1}}, {{2, 1}, {0, 1, 2}}, {{2, 1, 1}, {0, 1, 2, 3}}, {{2, 1, 2, 1}, {0, 1, 2, 4, 5, 3}}, {{2, 1, 2, 1, 1}, {0, 1, 2, 4, 5, 6, 3}},
        {{2, 1, 2, 2, 1}, {0, 1, 2, 4, 5, 6, 7, 3}},
    };
    constexpr size_t kFrames = 4;
    for (const Layout& layout : layouts) {
        const uint32_t channels = static_cast<uint32_t>(layout.place.size());
        std::vector<Sound> sounds;
        for (uint32_t ch = 0; ch < channels; ++ch) sounds.push_back(sine(2048 * kFrames, 0.01 + 0.03 * ch, 0.2 + 0.1 * ch));
        const Frames frames = plus_frames(sounds, layout.blocks, kFrames);
        CHECK(frames.right);
        const auto decoder = plus_decoder(channels);
        const Played played = play(*decoder, channels, 2048, frames.frame);
        CHECK(played.right);
        for (uint32_t ch = 0; ch < channels; ++ch) CHECK(nearness(sounds[ch], played.channel[layout.place[ch]], kPlusLate, 0) > 20);
    }
}

// Frames of a pair with lines in the first channel only.
std::vector<std::vector<uint8_t>> pair_frames(const std::function<void(plus::Block&)>& change, const BlockModes& how = {}) {
    Dice dice(24);
    std::vector<std::vector<uint8_t>> out;
    for (uint32_t frame = 0; frame < 3; ++frame) {
        const auto block = empty_block(2, 32);
        plus::Channel &first = block->channel[0], &second = block->channel[1];
        first.word_length.fill(3);
        first.scale_factor.fill(40);
        second.scale_factor.fill(40);
        second.table.fill(1);                           // empty zones that stay empty
        for (int16_t& line : first.line) line = static_cast<int16_t>(dice.from(-3, 3));
        settle(*block);
        change(*block);
        FrameWriter writer;
        CHECK(writer.add(*block, {}, how));
        out.push_back(writer.done());
    }
    return out;
}

TEST_CASE(lines_that_change_places) {
    const auto run = [](const std::vector<std::vector<uint8_t>>& frames) {
        const auto decoder = plus_decoder(2);
        const Played played = play(*decoder, 2, 2048, frames);
        CHECK(played.right);
        return played.channel;
    };
    const auto plain = run(pair_frames([](plus::Block&) {}));
    CHECK(!silent(plain[0]));
    CHECK(silent(plain[1]));

    const auto swapped = run(pair_frames([](plus::Block& block) { block.swapped.fill(true); }));
    CHECK(swapped[1] == plain[0]);
    CHECK(silent(swapped[0]));

    const auto both = run(pair_frames([](plus::Block& block) { block.swapped.fill(true), block.negated.fill(true); }));
    bool opposite = true;
    for (size_t i = 0; i < both[1].size(); ++i) opposite &= both[1][i] == -plain[0][i];
    CHECK(opposite);

    // One band only: the two channels together are what the first was.
    const auto one_band = run(pair_frames([](plus::Block& block) { block.swapped[3] = true; }));
    double worst = 0;
    for (size_t i = 0; i < plain[0].size(); ++i) {
        const double both_channels = static_cast<double>(one_band[0][i]) + static_cast<double>(one_band[1][i]);
        worst = std::max(worst, std::abs(both_channels - static_cast<double>(plain[0][i])));
    }
    CHECK_NEAR(worst, 0, 1e-6);
    CHECK(!silent(one_band[0]) && !silent(one_band[1]));

    // The second channel's empty zones with table 0 have the first one's lines.
    const auto repeated = run(pair_frames([](plus::Block& block) { block.channel[1].table.fill(0); }));
    CHECK(repeated[0] == plain[0]);
    CHECK(repeated[1] == plain[0]);

    const auto muted = run(pair_frames([](plus::Block& block) { block.muted = true; }));
    CHECK(silent(muted[0]) && silent(muted[1]));

    // What stands in the frame for noise over the whole spectrum is read over.
    BlockModes how;
    how.global_noise = true;
    CHECK(run(pair_frames([](plus::Block&) {}, how)) == plain);
    // Noise in the zones is heard, but softly.
    const auto noisy = run(pair_frames([](plus::Block& block) { block.channel[0].noise.fill(4); }));
    double difference = 0, all = 0;
    for (size_t i = 0; i < plain[0].size(); ++i) {
        difference += std::pow(static_cast<double>(noisy[0][i]) - static_cast<double>(plain[0][i]), 2);
        all += std::pow(static_cast<double>(plain[0][i]), 2);
    }
    CHECK(difference > 0);
    CHECK(difference < all / 4);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(who_can_be_decoded);
RUN(silence);
RUN(a_tone_and_noise);
RUN(gain_control_and_windows);
RUN(every_layout_of_channels);
RUN(lines_that_change_places);
TEST_MAIN_END
