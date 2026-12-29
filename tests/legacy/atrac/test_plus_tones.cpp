// The sines of ATRAC3plus as they come out of the decoder: frequency, loudness and phase over frames, and the moments they set in and end.
#include "nue_test.h"
#include "plus_stream.hpp"

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
// What a sine of the band is in the whole sound: a band is 1/32 of the sample rate wide, and every other one is upside down.
double cycles_per_sample(uint32_t band, uint32_t frequency) {
    const double inside = frequency / 1024.0;
    return (band + (band % 2 != 0 ? 1 - inside : inside)) / 32;
}

struct Fit { double loudness, rest; };                  // the sine of that frequency in `samples`, and how much of the energy is something else
Fit fit(const std::vector<float>& samples, size_t from, size_t to, double cycles) {
    double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0, xx = 0;
    for (size_t i = from; i < to; ++i) {
        const double angle = 2 * std::numbers::pi * cycles * static_cast<double>(i), s = std::sin(angle), c = std::cos(angle), x = static_cast<double>(samples[i]);
        ss += s * s, sc += s * c, cc += c * c, xs += x * s, xc += x * c, xx += x * x;
    }
    const double det = ss * cc - sc * sc, a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
    return {std::hypot(a, b), (xx - a * xs - b * xc) / xx};
}

struct Tone { uint32_t band, frequency, amplitude, phase; };
// `change(frame, set)` may alter what the frame tells.
template <typename Change>
std::vector<std::vector<float>> sound_of(const Tone& tone, uint32_t channels, uint32_t frames, Change&& change) {
    std::vector<std::vector<uint8_t>> out;
    const auto block = empty_block(channels, 32);
    for (uint32_t frame = 0; frame < frames; ++frame) {
        ToneSet set;
        set.bands = tone.band + 1;
        plus::Wave wave;
        wave.frequency = static_cast<uint16_t>(tone.frequency);
        wave.amplitude = static_cast<uint8_t>(tone.amplitude);
        wave.phase = static_cast<uint8_t>((tone.phase + 2 * tone.frequency * frame) % 32);      // so that it goes on: 128 samples, 2048 steps to a circle
        set.channel[0][tone.band].waves = {wave};
        change(frame, set);
        FrameWriter writer;
        CHECK(writer.add(*block, set));
        out.push_back(writer.done());
    }
    const auto decoder = plus_decoder(channels);
    const Played played = play(*decoder, channels, 2048, out);
    CHECK(played.right);
    return played.channel;
}

TEST_CASE(steady_tones) {
    for (const Tone& tone : {Tone{0, 480, 40, 3}, Tone{1, 560, 40, 30}, Tone{6, 512, 63, 0}, Tone{9, 401, 20, 17}, Tone{15, 600, 52, 9}}) {
        const auto sound = sound_of(tone, 1, 5, [](uint32_t, ToneSet&) {});
        const Fit found = fit(sound[0], 2048 + 400, sound[0].size(), cycles_per_sample(tone.band, tone.frequency));
        const double expected = std::exp2((tone.amplitude - 3.0) / 4) / 32768;
        CHECK_NEAR(found.loudness / expected, 1, 0.01);
        CHECK(found.rest < 2e-5);                       // the neighbours of a band let this much of its images through
        // In the first frame it only rises.
        CHECK(fit(sound[0], 0, 1024, cycles_per_sample(tone.band, tone.frequency)).loudness < expected / 2);
    }
}

TEST_CASE(tones_that_set_in_and_end) {
    const Tone tone{2, 500, 44, 5};
    const auto sound = sound_of(tone, 1, 6, [](uint32_t frame, ToneSet& set) {
        BandTones& own = set.channel[0][2];
        if (frame == 0) own.starts = true, own.start = 10;                      // in the half that this frame shares with the next: 2048 + 16 * 40 samples
        if (frame == 3) own.stops = true, own.stop = 5;                         // 4 * 2048 + 16 * 20 samples, and 4 steps of fading
        if (frame > 3) own.waves.clear();
    });
    const double cycles = cycles_per_sample(2, 500), expected = std::exp2(41.0 / 4) / 32768;
    constexpr size_t kBegin = 2048 + 640, kEnd = 4 * 2048 + 320 + 64;
    CHECK(std::all_of(sound[0].begin(), sound[0].begin() + kBegin, [](float sample) { return sample == 0.0f; }));
    const Fit found = fit(sound[0], kBegin + 64 + 384, kEnd - 64, cycles);
    CHECK_NEAR(found.loudness / expected, 1, 0.01);
    CHECK(found.rest < 1e-4);
    CHECK(std::all_of(sound[0].begin() + kEnd + 384, sound[0].end(), [](float sample) { return sample == 0.0f; }));
}

TEST_CASE(tones_of_a_pair) {
    const Tone tone{4, 512, 44, 5};
    const auto alone = sound_of(tone, 1, 4, [](uint32_t, ToneSet&) {});
    const auto silent = [](const std::vector<float>& samples) { return std::all_of(samples.begin(), samples.end(), [](float sample) { return sample == 0.0f; }); };

    const auto first_only = sound_of(tone, 2, 4, [](uint32_t, ToneSet&) {});
    CHECK(first_only[0] == alone[0]);
    CHECK(silent(first_only[1]));
    const auto shared = sound_of(tone, 2, 4, [](uint32_t, ToneSet& set) { set.shared[4] = true; });
    CHECK(shared[0] == alone[0]);
    CHECK(shared[1] == alone[0]);
    const auto exchanged = sound_of(tone, 2, 4, [](uint32_t, ToneSet& set) { set.exchanged[4] = true; });
    CHECK(silent(exchanged[0]));
    CHECK(exchanged[1] == alone[0]);
    const auto negated = sound_of(tone, 2, 4, [](uint32_t, ToneSet& set) { set.shared[4] = set.negated[4] = true; });
    CHECK(negated[0] == alone[0]);
    bool opposite = true;
    for (size_t i = 0; i < alone[0].size(); ++i) opposite &= negated[1][i] == -alone[0][i];
    CHECK(opposite);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(steady_tones);
RUN(tones_that_set_in_and_end);
RUN(tones_of_a_pair);
TEST_MAIN_END
