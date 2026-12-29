// Frames that are cut, changed or made of nothing but chance: silence and `false`, never a crash, and the next whole frame sounds as after a jump.
#include "nue_test.h"
#include "plus_stream.hpp"
#include "three_encoder.hpp"
#include <initializer_list>
#include <span>

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
struct Case {
    Stream stream;
    std::vector<std::vector<uint8_t>> frames;
};
bool silent(const std::vector<float>& samples) {
    return std::all_of(samples.begin(), samples.end(), [](float sample) { return sample == 0.0f; });
}

Case plus_case(uint32_t channels) {
    constexpr size_t kFrames = 4;
    std::vector<Sound> sounds;
    for (uint32_t ch = 0; ch < channels; ++ch) sounds.push_back(noise(2048 * kFrames, 0.3, 50 + ch));
    Case out;
    out.stream.channels = channels;
    const Frames made = plus_frames(sounds, channels == 1 ? std::vector<uint32_t>{1} : std::vector<uint32_t>{2}, kFrames);
    CHECK(made.right);
    out.frames = made.frame;
    out.stream.frame_bytes = static_cast<uint32_t>((longest(out.frames) + 7) / 8 * 8);
    for (auto& frame : out.frames) frame.resize(out.stream.frame_bytes);
    return out;
}
Case three_case(uint32_t channels, bool joint) {
    constexpr size_t kFrames = 5;
    Case out;
    out.stream.codec = Codec::Atrac3;
    out.stream.channels = channels;
    out.stream.joint_stereo = joint;
    out.stream.frame_bytes = 1200 * channels;
    std::vector<std::vector<ThreeUnit>> units(channels, std::vector<ThreeUnit>(kFrames));
    for (uint32_t ch = 0; ch < channels; ++ch) {
        const ThreeBands bands = split_in_four(noise(1024 * kFrames, 0.3, 60 + ch));
        for (size_t frame = 0; frame < kFrames; ++frame) three_encode(bands, frame, {}, units[ch][frame]);
    }
    for (size_t frame = 0; frame < kFrames; ++frame) {
        if (joint) out.frames.push_back(three_joint_frame(units[0][frame], units[1][frame], {}, out.stream.frame_bytes));
        else if (channels == 1) out.frames.push_back(three_frame({units[0][frame]}, out.stream.frame_bytes));
        else out.frames.push_back(three_frame({units[0][frame], units[1][frame]}, out.stream.frame_bytes));
        CHECK_EQ(out.frames.back().size(), size_t{out.stream.frame_bytes});
    }
    return out;
}
const std::vector<Case>& cases() {
    static const std::vector<Case> all = {plus_case(1), plus_case(2), three_case(1, false), three_case(2, false), three_case(2, true)};
    return all;
}

TEST_CASE(jumps_and_losses) {
    for (const Case& one : cases()) {
        const auto decoder = Decoder::create(one.stream);
        CHECK(decoder != nullptr);
        const uint32_t samples = frame_samples(one.stream.codec) * one.stream.channels;
        std::vector<float> first(samples), second(samples), again(samples), out(samples, 1.0f);
        CHECK(decoder->decode(one.frames[1], first));
        CHECK(decoder->decode(one.frames[2], second));
        CHECK(first != second);

        decoder->reset();
        CHECK(decoder->decode(one.frames[1], again));
        CHECK(again == first);
        CHECK(decoder->decode(one.frames[2], again));
        CHECK(again == second);

        // More than a frame: the rest does not count. Less: damaged, and all that waited is gone.
        decoder->reset();
        std::vector<uint8_t> longer = one.frames[1];
        longer.insert(longer.end(), 100, 0xAA);
        CHECK(decoder->decode(longer, again));
        CHECK(again == first);
        CHECK(!decoder->decode(std::span<const uint8_t>(one.frames[2]).first(one.frames[2].size() - 1), out));
        CHECK(silent(out));
        out.assign(samples, 1.0f);
        CHECK(!decoder->decode({}, out));
        CHECK(silent(out));
        CHECK(decoder->decode(one.frames[1], again));
        CHECK(again == first);

        // No room for the samples.
        std::vector<float> small(samples - 1);
        CHECK(!decoder->decode(one.frames[1], small));
        // More room than needed: silence behind.
        std::vector<float> large(samples + 5, 1.0f);
        decoder->reset();
        CHECK(decoder->decode(one.frames[1], large));
        CHECK(std::equal(first.begin(), first.end(), large.begin()));
        CHECK(large[samples] == 0.0f && large.back() == 0.0f);
    }
}

TEST_CASE(cut_frames) {
    // Without a size in the stream, a frame is what it is given: cut anywhere, it is damaged.
    for (const Case& one : cases()) {
        if (one.stream.joint_stereo) continue;          // there the end is the beginning of the second channel
        Stream stream = one.stream;
        stream.frame_bytes = 0;
        const auto decoder = Decoder::create(stream);
        std::vector<float> out(size_t{frame_samples(stream.codec)} * stream.channels);
        const std::vector<uint8_t>& frame = one.frames[1];
        CHECK(decoder->decode(frame, out));
        size_t used = frame.size() / (stream.codec == Codec::Atrac3 ? stream.channels : 1);
        while (used != 0 && frame[used - 1] == 0) --used;
        for (size_t bytes = 0; bytes + 3 < used; bytes += 7) {
            const size_t all = stream.codec == Codec::Atrac3 ? bytes * stream.channels : bytes;
            out.assign(out.size(), 1.0f);
            CHECK(!decoder->decode(std::span<const uint8_t>(frame).first(all), out));
            CHECK(silent(out));
        }
    }
}

TEST_CASE(changed_bits_and_chance) {
    Dice dice(70);
    uint32_t right = 0, wrong = 0;
    for (const Case& one : cases()) {
        const auto decoder = Decoder::create(one.stream);
        std::vector<float> out(size_t{frame_samples(one.stream.codec)} * one.stream.channels);
        for (uint32_t round = 0; round < 700; ++round) {
            std::vector<uint8_t> frame = one.frames[dice.below(static_cast<uint32_t>(one.frames.size()))];
            const uint32_t bytes = static_cast<uint32_t>(frame.size());
            if (round % 4 == 0) {
                for (uint8_t& byte : frame) byte = static_cast<uint8_t>(dice.below(256));
                // So that it gets beyond the first bits.
                if (one.stream.codec == Codec::Atrac3plus) frame[0] = static_cast<uint8_t>((one.stream.channels - 1) << 5 | (frame[0] & 0x1F));
                else frame[0] = static_cast<uint8_t>(0xA0 | (frame[0] & 3));
            } else {
                for (uint32_t i = 1 + dice.below(6); i-- > 0;) {
                    const uint32_t at = dice.below(round % 4 == 1 ? 40 : bytes);        // most of what can go wrong stands at the beginning
                    frame[at] = static_cast<uint8_t>(frame[at] ^ (1u << dice.below(8)));
                }
            }
            const bool good = decoder->decode(frame, out);
            ++(good ? right : wrong);
            CHECK(good || silent(out));
            CHECK(std::all_of(out.begin(), out.end(), [](float sample) { return std::isfinite(sample); }));
        }
    }
    std::printf("  %u frames decoded, %u refused\n", right, wrong);
    CHECK(right != 0 && wrong != 0);
}

TEST_CASE(blocks_out_of_place) {
    const auto mono = empty_block(1, 28), pair = empty_block(2, 28);
    std::vector<float> out(4096);
    const auto decodes = [&](uint32_t channels, const std::vector<uint8_t>& frame) { return plus_decoder(channels)->decode(frame, out); };
    const auto frame_of = [](std::initializer_list<const plus::Block*> blocks) {
        FrameWriter writer;
        for (const plus::Block* block : blocks) CHECK(writer.add(*block));
        return writer.done(100);
    };
    CHECK(decodes(1, frame_of({mono.get()})));
    CHECK(decodes(2, frame_of({pair.get()})));
    CHECK(!decodes(2, frame_of({mono.get()})));                                 // one where a pair has to be
    CHECK(!decodes(1, frame_of({pair.get()})));
    CHECK(!decodes(1, frame_of({mono.get(), mono.get()})));                     // too many
    CHECK(!decodes(1, frame_of({})));                                           // none
    {   // A block of the third kind after the others is read over, before them it is an error.
        FrameWriter after, before;
        CHECK(after.add(*mono));
        after.bits.put(2, 2), after.bits.put(0xABCDEF, 24);
        CHECK(decodes(1, after.done(100)));
        before.bits.put(2, 2);
        CHECK(before.add(*mono));
        CHECK(!decodes(1, before.done(100)));
    }
    std::vector<uint8_t> first_bit = frame_of({mono.get()});
    first_bit[0] = static_cast<uint8_t>(first_bit[0] | 0x80);
    CHECK(!decodes(1, first_bit));
    CHECK(!decodes(1, frame_of({empty_block(1, 30).get()})));                   // 29 to 31 zones do not exist
}
}  // namespace

TEST_MAIN_BEGIN
RUN(jumps_and_losses);
RUN(cut_frames);
RUN(changed_bits_and_chance);
RUN(blocks_out_of_place);
TEST_MAIN_END
