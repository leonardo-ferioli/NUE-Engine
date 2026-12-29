// The side information of ATRAC3plus: word lengths, scale factors and code tables in every coding mode, written by the test and read back; and values that no frame may have.
#include "nue_test.h"
#include "plus_writer.hpp"

using namespace atrac_test;
using nue::legacy::atrac::BitReader;

namespace {
constexpr std::array<uint32_t, 7> kZoneCounts = {1, 2, 7, 12, 23, 28, 32};

int32_t close_to(Dice& dice, int32_t value, int32_t apart, int32_t most) { return std::clamp(value + dice.from(-apart, apart), 0, most); }

// Word lengths that the mode can probably say: they stay close to what they are told against.
void deal_lengths(Dice& dice, plus::Block& block, uint32_t ch, LengthMode& how) {
    how.coded = how.rest != 0 ? dice.below(block.zones + 1) : block.zones;
    how.coded = std::min(how.coded, 31u);
    how.distance = dice.below(4);
    how.in_full = dice.below(std::min(how.coded, 31u) + 1);
    how.least = dice.below(6);
    how.bits = dice.below(4);
    how.start = dice.below(8);
    how.shape = dice.below(16);
    const uint32_t coded = how.rest != 0 ? how.coded : block.zones;
    const auto& first = block.channel[0].word_length;
    Row raw{};
    int32_t offset = 0;                                 // from the first channel's
    for (uint32_t zone = 0; zone < block.zones; ++zone) {
        if (zone < coded) {
            if (how.mode == 0) raw[zone] = dice.from(0, 7);
            else if (how.mode == 3) raw[zone] = zone == 0 ? dice.from(0, 3) : close_to(dice, raw[zone - 1], 1, 7);
            else if (ch != 0) raw[zone] = (first[zone] + (offset = how.mode == 1 ? dice.from(-1, 1) : offset + dice.from(-1, 1))) & 7;
            else if (how.mode == 1) raw[zone] = zone < how.in_full ? dice.from(0, 7) : std::min(7, static_cast<int32_t>(how.least + dice.below(1u << how.bits)));
            else raw[zone] = close_to(dice, on_shape(static_cast<int32_t>(how.start), plus::kWordLengthShapes[how.start][how.shape], zone), dice.below(3) == 0 ? 1 : 0, 7);
        } else {
            raw[zone] = how.rest == 2 ? (ch != 0 ? dice.from(0, 1) : 1) : how.rest == 3 && zone < border_of(how, block.zones, ch) ? 1 : 0;
        }
    }
    for (uint32_t zone = 0; zone < block.zones; ++zone)
        block.channel[ch].word_length[zone] = static_cast<uint8_t>(raw[zone] + (how.weights != 0 ? plus::kWordLengthWeights[3 * ch + how.weights - 1][zone] : 0));
}

bool deal_and_read_lengths(Dice& dice, uint32_t ch, LengthMode how) {
    for (uint32_t attempt = 0; attempt < 4000; ++attempt) {
        const auto block = empty_block(2, kZoneCounts[dice.below(kZoneCounts.size())]);
        if (ch != 0)
            for (uint32_t zone = 0; zone < block->zones; ++zone) block->channel[0].word_length[zone] = static_cast<uint8_t>(dice.below(8));
        deal_lengths(dice, *block, ch, how);
        BitWriter bits;
        if (!put_word_lengths(bits, *block, ch, how)) continue;
        const auto read = std::make_unique<plus::Block>(*block);
        read->channel[ch].word_length.fill(9);
        CHECK(reads(bits, [&](BitReader& in) { return plus::read_word_lengths(in, *read, ch); }));
        bool same = true;
        for (uint32_t zone = 0; zone < plus::kZones; ++zone) same &= read->channel[ch].word_length[zone] == (zone < block->zones ? block->channel[ch].word_length[zone] : 0);
        CHECK(same);
        return true;
    }
    return false;
}

TEST_CASE(word_lengths_in_every_mode) {
    Dice dice(1);
    for (uint32_t ch = 0; ch < 2; ++ch) {
        for (uint32_t round = 0; round < 20; ++round) CHECK(deal_and_read_lengths(dice, ch, {}));
        for (uint32_t mode = 1; mode < 4; ++mode) {
            const bool weighted = mode == 3 || (mode == 1 && ch == 0);
            for (uint32_t code = 0; code < (mode == 1 && ch == 0 ? 1u : mode == 2 && ch == 0 ? 2u : 4u); ++code) {
                for (uint32_t rest = 0; rest < 4; ++rest) {
                    for (uint32_t round = 0; round < 8; ++round) {
                        LengthMode how;
                        how.mode = mode, how.code = code, how.rest = rest;
                        how.pairs = mode == 2 && ch == 0 && round % 2 != 0;
                        CHECK(deal_and_read_lengths(dice, ch, how));
                    }
                }
                for (uint32_t weights = 1; weighted && weights < 4; ++weights) {
                    LengthMode how;
                    how.mode = mode, how.code = code, how.weights = weights;
                    CHECK(deal_and_read_lengths(dice, ch, how));
                }
            }
        }
    }
}

TEST_CASE(word_lengths_that_cannot_be) {
    const auto block = empty_block(2, 12);
    {   // more zones told than there are
        BitWriter bits;
        bits.put(2, 2), bits.put(1, 2), bits.put(13, 5);
        CHECK(!reads(bits, [&](BitReader& in) { return plus::read_word_lengths(in, *block, 0); }));
    }
    {   // more in full than are told
        BitWriter bits;
        bits.put(1, 2), bits.put(0, 2), bits.put(1, 2), bits.put(4, 5), bits.put(5, 5);
        CHECK(!reads(bits, [&](BitReader& in) { return plus::read_word_lengths(in, *block, 0); }));
    }
    for (uint32_t weights = 1; weights < 4; ++weights) {     // 7 in every zone, and the weights on top
        BitWriter bits;
        bits.put(1, 2), bits.put(weights, 2), bits.put(0, 2), bits.put(0, 5), bits.put(0, 2), bits.put(7, 3);
        bool above = false;
        for (uint32_t zone = 0; zone < 12; ++zone) above |= plus::kWordLengthWeights[weights - 1][zone] > 0;
        CHECK_EQ(reads(bits, [&](BitReader& in) { return plus::read_word_lengths(in, *block, 0); }), !above);
    }
}

void deal_factors(Dice& dice, plus::Block& block, uint32_t ch, FactorMode& how) {
    const uint32_t used = block.used_zones;
    how.in_full = dice.below(std::min(used, 31u) + 1);
    how.bits = dice.below(how.weights == 3 ? 4 : 7);
    how.least = how.weights == 3 ? dice.from(-7, 8) : dice.from(0, 40);
    how.start = dice.below(64);
    how.shape = dice.below(64);
    const auto& first = block.channel[0].scale_factor;
    auto& own = block.channel[ch].scale_factor;
    int32_t distance = dice.from(-8, 7);
    for (uint32_t zone = 0; zone < used; ++zone) {
        const int32_t shape = on_shape(static_cast<int32_t>(how.start), plus::kScaleFactorShapes[how.shape], zone), above = static_cast<int32_t>(dice.below(1u << how.bits));
        const int32_t weight = how.weights == 1 ? static_cast<int32_t>(zone / 2) : how.weights == 2 ? static_cast<int32_t>(zone / 3) : 0;
        int32_t value;
        if (how.mode == 0 || (how.mode == 3 && ch == 0 && how.weights != 3) || (ch != 0 && how.mode != 3)) value = dice.from(0, 63 - weight);
        else if (ch != 0) value = first[zone];
        else if (how.mode == 2) value = shape + dice.from(-7, 7);
        else if (how.mode == 3) value = shape + distance;
        else if (how.weights == 3) value = shape + (zone < how.in_full ? dice.from(-7, 8) : how.least + above);
        else value = zone < how.in_full ? dice.from(0, 63 - weight) : std::min(how.least + above, 63) - weight;
        own[zone] = static_cast<uint8_t>(value & 63);
        distance += dice.from(-7, 7);
    }
}

TEST_CASE(scale_factors_in_every_mode) {
    Dice dice(2);
    const auto deal_and_read = [&](uint32_t ch, FactorMode how) {
        for (uint32_t attempt = 0; attempt < 4000; ++attempt) {
            const auto block = empty_block(2, 32);
            block->used_zones = kZoneCounts[dice.below(kZoneCounts.size())];
            for (uint32_t zone = 0; ch != 0 && zone < block->used_zones; ++zone) block->channel[0].scale_factor[zone] = static_cast<uint8_t>(dice.below(64));
            deal_factors(dice, *block, ch, how);
            BitWriter bits;
            if (!put_scale_factors(bits, *block, ch, how)) continue;
            const auto read = std::make_unique<plus::Block>(*block);
            read->channel[ch].scale_factor.fill(99);
            CHECK(reads(bits, [&](BitReader& in) { return plus::read_scale_factors(in, *read, ch); }));
            CHECK(std::equal(read->channel[ch].scale_factor.begin(), read->channel[ch].scale_factor.begin() + block->used_zones, block->channel[ch].scale_factor.begin()));
            return true;
        }
        return false;
    };
    for (uint32_t round = 0; round < 12; ++round) {
        for (uint32_t ch = 0; ch < 2; ++ch) {
            CHECK(deal_and_read(ch, {}));
            for (uint32_t mode = 1; mode < 4; ++mode)
                for (uint32_t code = 0; code < 4; ++code)
                    for (uint32_t weights = 0; weights < (ch == 0 && mode != 2 ? 4u : 1u); ++weights) {
                        FactorMode how;
                        how.mode = mode, how.code = code, how.weights = weights;
                        CHECK(deal_and_read(ch, how));
                    }
        }
    }
    // Zones told in full beyond those that are used: their bits are there, and are passed over.
    const auto block = empty_block(1, 32);
    block->used_zones = 5;
    FactorMode how;
    how.mode = 1, how.weights = 3, how.in_full = 31, how.start = 40, how.shape = 3;
    for (uint32_t zone = 0; zone < 5; ++zone) block->channel[0].scale_factor[zone] = static_cast<uint8_t>(on_shape(40, plus::kScaleFactorShapes[3], zone));
    BitWriter bits;
    CHECK(put_scale_factors(bits, *block, 0, how));
    CHECK(reads(bits, [&](BitReader& in) { return plus::read_scale_factors(in, *block, 0); }));
    CHECK_EQ(block->channel[0].scale_factor[4], on_shape(40, plus::kScaleFactorShapes[3], 4));
}

TEST_CASE(scale_factors_that_cannot_be) {
    const auto block = empty_block(1, 32);
    block->used_zones = 12;
    const auto refused = [&](const BitWriter& bits) { return !reads(bits, [&](BitReader& in) { return plus::read_scale_factors(in, *block, 0); }); };
    BitWriter too_many, too_wide, too_low;
    too_many.put(1, 2), too_many.put(0, 2), too_many.put(13, 5), too_many.put(0, 3), too_many.put(20, 6);
    too_wide.put(1, 2), too_wide.put(0, 2), too_wide.put(0, 5), too_wide.put(7, 3), too_wide.put(20, 6);
    too_low.put(1, 2), too_low.put(1, 2), too_low.put(0, 5), too_low.put(0, 3), too_low.put(2, 6);      // 2 in every zone, less half the zone's number
    CHECK(refused(too_many));
    CHECK(refused(too_wide));
    CHECK(refused(too_low));
}

TEST_CASE(code_tables_in_every_mode) {
    Dice dice(3);
    for (uint32_t round = 0; round < 40; ++round) {
        for (uint32_t ch = 0; ch < 2; ++ch) {
            for (uint32_t mode = 0; mode < 4; ++mode) {
                for (uint32_t kind = 0; kind < 4; ++kind) {
                    const bool all_tables = kind % 2 != 0;
                    TableMode how;
                    how.mode = mode, how.counted = kind >= 2;
                    const auto block = empty_block(2, 32);
                    for (plus::Channel& channel : block->channel) {
                        for (uint32_t zone = 0; zone < 32; ++zone) channel.word_length[zone] = static_cast<uint8_t>(dice.below(3) == 0 ? 0 : 1 + dice.below(7));
                        channel.second_set = dice.below(2) != 0;
                    }
                    settle(*block);
                    how.coded = how.counted ? dice.below(std::min(block->used_zones, 31u) + 1) : 32;
                    for (uint32_t one = 0; one < 2; ++one) {
                        plus::Channel& own = block->channel[one];
                        for (uint32_t zone = 0; zone < block->used_zones; ++zone) {
                            if (own.word_length[zone] != 0) own.table[zone] = static_cast<uint8_t>(dice.below(all_tables ? 8 : 4));
                            else own.table[zone] = static_cast<uint8_t>(one != 0 && block->channel[0].word_length[zone] != 0 ? dice.below(2) : 0);
                            if (one == ch && ((ch == 0 && mode == 3) || zone >= how.coded)) own.table[zone] = 0;
                        }
                    }
                    BitWriter bits;
                    CHECK(put_code_tables(bits, *block, ch, all_tables, how));
                    const auto read = std::make_unique<plus::Block>(*block);
                    read->channel[ch].table.fill(9);
                    read->channel[ch].second_set = !block->channel[ch].second_set;
                    CHECK(reads(bits, [&](BitReader& in) { return plus::read_code_tables(in, *read, ch, all_tables); }));
                    CHECK(std::equal(read->channel[ch].table.begin(), read->channel[ch].table.begin() + block->used_zones, block->channel[ch].table.begin()));
                    CHECK(read->channel[ch].second_set == block->channel[ch].second_set);
                }
            }
        }
    }
    const auto block = empty_block(1, 32);
    block->used_zones = 12;
    BitWriter bits;
    bits.put(0, 1), bits.put(0, 2), bits.put(1, 1), bits.put(13, 5);            // more than there are
    CHECK(!reads(bits, [&](BitReader& in) { return plus::read_code_tables(in, *block, 0, true); }));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(word_lengths_in_every_mode);
RUN(word_lengths_that_cannot_be);
RUN(scale_factors_in_every_mode);
RUN(scale_factors_that_cannot_be);
RUN(code_tables_in_every_mode);
TEST_MAIN_END
