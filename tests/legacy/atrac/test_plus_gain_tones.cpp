// Gain control and tones of ATRAC3plus in every coding mode, written by the test and read back.
#include "nue_test.h"
#include "plus_writer.hpp"

using namespace atrac_test;
using nue::legacy::atrac::BitReader;
using nue::legacy::atrac::GainCurve;

namespace {
bool same(const GainCurve& a, const GainCurve& b) {
    return a.points == b.points && std::equal(a.level.begin(), a.level.begin() + a.points, b.level.begin()) && std::equal(a.place.begin(), a.place.begin() + a.points, b.place.begin());
}

// Neighbouring levels differ: a point that changes nothing cannot be told as a step.
GainCurve deal_curve(Dice& dice, uint32_t most) {
    GainCurve out;
    out.points = dice.below(most + 1);
    uint32_t taken = 0;
    for (uint32_t i = 0; i < out.points; ++i) {
        do out.level[i] = static_cast<uint8_t>(dice.below(16));
        while (i != 0 && out.level[i] == out.level[i - 1]);
        const uint32_t room = 32 - taken - (out.points - i - 1);                // places still free for this point
        taken += dice.below(room < 9 ? room : 9);
        out.place[i] = static_cast<uint8_t>(taken++);
    }
    return out;
}
// Within the few bits that the least values leave.
GainCurve deal_narrow(Dice& dice, const GainMode& how) {
    GainCurve out;
    out.points = how.count_least + dice.below(1u << how.count_bits);
    uint32_t last = 0;
    for (uint32_t i = 0; i < out.points; ++i) {
        out.level[i] = static_cast<uint8_t>(how.level_least + dice.below(1u << how.level_bits));
        last = how.place_least + i + (i == 0 ? dice.below(2) : last - how.place_least - (i - 1) + dice.below(2));
        out.place[i] = static_cast<uint8_t>(last);
    }
    return out;
}

TEST_CASE(gain_in_every_mode) {
    Dice dice(7);
    for (uint32_t ch = 0; ch < 2; ++ch) {
        for (uint32_t modes = 0; modes < 64; ++modes) {                         // all pairings of the three parts
            for (uint32_t round = 0; round < 12; ++round) {
                GainMode how;
                how.counts = modes % 4, how.levels = modes / 4 % 4, how.places = modes / 16;
                how.told = 1 + dice.below(16);
                how.meant = round % 3 == 0 ? how.told + dice.below(17 - how.told) : 0;
                how.apart = round % 2 != 0;
                const bool narrow = ch == 0 && (how.counts == 3 || how.levels == 3 || how.places == 3);
                if (narrow) {
                    how.count_bits = 1 + dice.below(2), how.count_least = dice.below(4);
                    how.level_bits = 2, how.level_least = dice.below(13);
                    how.place_bits = 4, how.place_least = dice.below(12);
                }
                const auto block = empty_block(2, 32);
                for (uint32_t band = 0; band < how.told; ++band) {
                    GainCurve& first = block->channel[0].gain[band];
                    GainCurve& second = block->channel[1].gain[band];
                    first = narrow ? deal_narrow(dice, how) : deal_curve(dice, 7);
                    if (narrow && (how.levels == 1 || how.levels == 2))         // steps between levels, told as such
                        for (uint32_t i = 1; i < first.points; ++i)
                            if (first.level[i] == first.level[i - 1]) first.level[i] = static_cast<uint8_t>(first.level[i] ^ 1);
                    second = deal_curve(dice, 7);
                    if (ch == 0) continue;
                    // What a mode takes from the first channel has to be there.
                    if (how.counts == 3) second = first;
                    if (dice.below(3) == 0) second = first;
                    if (how.levels == 3)
                        for (uint32_t i = 0; i < second.points; ++i) second.level[i] = i < first.points ? first.level[i] : 7;
                    if (how.places == 3) {
                        for (uint32_t i = 0; i < second.points && i < first.points; ++i) second.place[i] = first.place[i];
                        for (uint32_t i = first.points; i < second.points; ++i) second.place[i] = static_cast<uint8_t>(i != 0 ? second.place[i - 1] + 1 : 0);
                        if (second.points != 0 && second.place[second.points - 1] > 31) second = first;
                    }
                }
                BitWriter bits;
                CHECK(put_gain(bits, *block, ch, how));
                const auto read = std::make_unique<plus::Block>(*block);
                CHECK(reads(bits, [&](BitReader& in) { return plus::read_gain(in, *read, ch); }));
                bool right = true;
                for (uint32_t band = 0; band < 16; ++band) {
                    const uint32_t from = band < how.told ? band : how.told - 1;
                    right &= same(read->channel[ch].gain[band], band < std::max(how.told, how.meant) ? block->channel[ch].gain[from] : GainCurve{});
                }
                CHECK(right);
            }
        }
    }
}

TEST_CASE(gain_that_cannot_be) {
    const auto block = empty_block(1, 32);
    const auto refused = [&](const BitWriter& bits) { return !reads(bits, [&](BitReader& in) { return plus::read_gain(in, *block, 0); }); };
    const auto begin = [](BitWriter& bits) { bits.put(1, 1), bits.put(0, 4), bits.put(0, 1); };    // one band
    BitWriter back, many, high;
    begin(back);                                        // the second point stands before the first
    back.put(0, 2), back.put(2, 3), back.put(0, 2), back.put(3, 4), back.put(4, 4), back.put(0, 2), back.put(9, 5), back.put(8, 5);
    begin(many);                                        // eight points
    many.put(3, 2), many.put(1, 2), many.put(7, 3), many.put(1, 1);
    begin(high);                                        // level 16
    high.put(0, 2), high.put(1, 3), high.put(3, 2), high.put(1, 2), high.put(15, 4), high.put(1, 1);
    CHECK(refused(back));
    CHECK(refused(many));
    CHECK(refused(high));
    BitWriter none;
    none.flag(false);
    CHECK(reads(none, [&](BitReader& in) { return plus::read_gain(in, *block, 0); }));
    CHECK_EQ(block->channel[0].gain[0].points, 0u);
}

// --- tones

void deal_moments(Dice& dice, BandTones& out) {
    out.starts = dice.below(2) != 0;
    out.stops = dice.below(2) != 0;
    out.start = out.starts ? dice.below(32) : 0;
    out.stop = out.stops ? dice.below(32) : 32;
}
std::vector<plus::Wave> deal_waves(Dice& dice, uint32_t count, bool coded_amplitudes) {
    std::vector<plus::Wave> out(count);
    uint32_t last = 0;
    for (plus::Wave& wave : out) {
        last += dice.below((1024 - last) / 2);          // ascending: every way to tell them can
        wave.frequency = static_cast<uint16_t>(last);
        wave.amplitude = static_cast<uint8_t>(coded_amplitudes ? 20 + dice.below(32) : dice.below(64));
        wave.phase = static_cast<uint8_t>(dice.below(32));
    }
    return out;
}

bool finds(const plus::Block& read, uint32_t ch, uint32_t band, const BandTones& told) {
    const plus::WaveGroup& group = read.channel[ch].waves[band];
    if (group.count != told.waves.size() || group.starts != told.starts || group.stops != told.stops || group.start != told.start || group.stop != told.stop) return false;
    for (size_t i = 0; i < told.waves.size(); ++i) {
        const plus::Wave& wave = read.tones.wave[group.first + i];
        if (wave.frequency != told.waves[i].frequency || wave.amplitude != told.waves[i].amplitude || wave.phase != told.waves[i].phase) return false;
    }
    return true;
}

TEST_CASE(tones_in_every_mode) {
    Dice dice(8);
    for (uint32_t channels = 1; channels < 3; ++channels) {
        for (uint32_t modes = 0; modes < 128; ++modes) {
            for (uint32_t round = 0; round < 6; ++round) {
                std::array<ToneMode, 2> how{};
                how[0].counts = modes % 2, how[0].amplitudes = modes / 2 % 2, how[0].downwards = round % 2 != 0;
                how[1].counts = modes / 4 % 4, how[1].amplitudes = modes / 16 % 4, how[1].frequency_changes = modes / 64 != 0;
                how[1].downwards = round % 2 == 0, how[1].moments_copied = round % 3 == 0;

                ToneSet set;
                set.bands = 1 + dice.below(16);
                uint32_t left = 48;
                for (uint32_t band = 0; band < set.bands; ++band) {
                    set.shared[band] = dice.below(3) == 0, set.exchanged[band] = dice.below(3) == 0, set.negated[band] = dice.below(3) == 0;
                    BandTones &first = set.channel[0][band], &second = set.channel[1][band];
                    deal_moments(dice, first);
                    deal_moments(dice, second);
                    first.waves = deal_waves(dice, dice.below(std::min(left / 2 + 1, how[0].counts != 0 ? 8u : 6u)), how[0].amplitudes == 1);
                    left -= static_cast<uint32_t>(first.waves.size());
                    if (channels == 1 || set.shared[band]) continue;
                    if (how[1].moments_copied) second.starts = first.starts, second.stops = first.stops, second.start = first.start, second.stop = first.stop;
                    const uint32_t count = how[1].counts == 2 ? std::min(left, static_cast<uint32_t>(first.waves.size()) + dice.below(3)) : std::min(left, dice.below(6));
                    second.waves = deal_waves(dice, how[1].counts == 3 ? static_cast<uint32_t>(first.waves.size()) : count, how[1].amplitudes == 1);
                    left -= static_cast<uint32_t>(second.waves.size());
                    for (size_t i = 0; how[1].frequency_changes && i < second.waves.size(); ++i) {
                        const int32_t like = first.waves.empty() ? 0 : first.waves[std::min(i, first.waves.size() - 1)].frequency;
                        second.waves[i].frequency = static_cast<uint16_t>(std::clamp(like + dice.from(-60, 60) / static_cast<int32_t>(1 + dice.below(12)), 0, 1023));
                    }
                    for (size_t i = 0; how[1].amplitudes >= 2 && i < second.waves.size(); ++i) {
                        const plus::Wave* like = partner(second, first, i);
                        const int32_t expected = like ? like->amplitude : how[1].amplitudes == 2 ? 34 : 32;
                        second.waves[i].amplitude = static_cast<uint8_t>(how[1].amplitudes == 2 ? std::clamp(expected + dice.from(-15, 15), 0, 63) : expected);
                    }
                }
                BitWriter bits;
                CHECK(put_tones(bits, set, channels, how));
                const auto read = empty_block(channels, 32);
                CHECK(reads(bits, [&](BitReader& in) { return plus::read_tones(in, *read); }));
                bool right = true;
                for (uint32_t band = 0; band < set.bands; ++band) {
                    const uint32_t shared_with = set.shared[band] ? 0 : 1;
                    const bool exchanged = channels == 2 && set.exchanged[band];
                    right &= finds(*read, exchanged ? 1 : 0, band, set.channel[0][band]);
                    if (channels == 2) right &= finds(*read, exchanged ? 0 : 1, band, set.channel[shared_with][band]);
                    right &= read->tones.negated[band] == (channels == 2 && set.negated[band]);
                }
                CHECK(right);
            }
        }
    }
}

TEST_CASE(tones_that_cannot_be) {
    const auto block = empty_block(1, 32);
    const auto refused = [&](const BitWriter& bits) { return !reads(bits, [&](BitReader& in) { return plus::read_tones(in, *block); }); };
    BitWriter one_amplitude;                            // the way of telling amplitudes that nobody knows whole
    one_amplitude.put(1, 1), one_amplitude.put(0, 1);
    CHECK(refused(one_amplitude));

    ToneSet set;                                        // 4 x 13 sines
    set.bands = 4;
    for (uint32_t band = 0; band < 4; ++band) set.channel[0][band].waves.assign(13, plus::Wave{});
    BitWriter many;
    CHECK(put_tones(many, set, 1, {}));
    CHECK(refused(many));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(gain_in_every_mode);
RUN(gain_that_cannot_be);
RUN(tones_in_every_mode);
RUN(tones_that_cannot_be);
TEST_MAIN_END
