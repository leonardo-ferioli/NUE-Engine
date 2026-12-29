// Writes whole blocks and frames of ATRAC3plus. With no modes given, everything is coded in the plainest way.
#pragma once
#include "plus_gain_writer.hpp"
#include "plus_side_writer.hpp"
#include "plus_tone_writer.hpp"
#include <memory>

namespace atrac_test {

struct BlockModes {
    std::array<LengthMode, 2> lengths{};
    std::array<FactorMode, 2> factors{};
    std::array<TableMode, 2> tables{};
    bool all_tables = true;
    std::array<GainMode, 2> gain{};
    std::array<ToneMode, 2> tones{};
    bool global_noise = false;
};

// Counts what follows from the word lengths. For the second channel's empty zones that repeat the first one's lines, see put_spectrum.
inline void settle(plus::Block& block) {
    block.used_zones = 0;
    for (uint32_t ch = 0; ch < block.channels; ++ch)
        for (uint32_t zone = 0; zone < block.zones; ++zone)
            if (block.channel[ch].word_length[zone] != 0) block.used_zones = std::max(block.used_zones, zone + 1);
    block.bands = plus::kZoneEdge[block.zones - 1] / plus::kBandLines + 1;
    block.coded_bands = block.used_zones != 0 ? plus::kZoneEdge[block.used_zones - 1] / plus::kBandLines + 1 : 0;
}

inline std::unique_ptr<plus::Block> empty_block(uint32_t channels, uint32_t zones) {
    auto block = std::make_unique<plus::Block>();
    block->channels = channels;
    block->zones = zones;
    for (plus::Channel& channel : block->channel) channel.noise.fill(plus::kNoiseOff);
    settle(*block);
    return block;
}

// `block` is settled. The tones in it are not looked at: they come from `tones`.
inline bool put_block(BitWriter& out, const plus::Block& block, const ToneSet& tones = {}, const BlockModes& how = {}) {
    bool right = true;
    out.put(block.zones - 1, 5);
    out.flag(block.muted);
    for (uint32_t ch = 0; ch < block.channels; ++ch) right &= put_word_lengths(out, block, ch, how.lengths[ch]);
    if (block.used_zones != 0) {
        for (uint32_t ch = 0; ch < block.channels; ++ch) right &= put_scale_factors(out, block, ch, how.factors[ch]);
        out.flag(how.all_tables);
        for (uint32_t ch = 0; ch < block.channels; ++ch) right &= put_code_tables(out, block, ch, how.all_tables, how.tables[ch]);
    }
    for (uint32_t ch = 0; ch < block.channels; ++ch) right &= put_spectrum(out, block, ch, how.all_tables);
    if (block.channels == 2) {
        put_flags(out, block.swapped, block.coded_bands);
        put_flags(out, block.negated, block.coded_bands);
    }
    for (uint32_t ch = 0; ch < block.channels; ++ch) put_flags(out, block.channel[ch].steep, block.bands);
    for (uint32_t ch = 0; ch < block.channels; ++ch) {
        const auto& gain = block.channel[ch].gain;
        if (std::any_of(gain.begin(), gain.end(), [](const nue::legacy::atrac::GainCurve& curve) { return curve.points != 0; })) right &= put_gain(out, block, ch, how.gain[ch]);
        else out.flag(false);
    }
    right &= put_tones(out, tones, block.channels, how.tones);
    out.flag(how.global_noise);
    if (how.global_noise) out.put(0xA5, 8);
    return right;
}

struct FrameWriter {                                    // a zero bit, blocks, an end mark
    BitWriter bits;
    FrameWriter() { bits.flag(false); }
    bool add(const plus::Block& block, const ToneSet& tones = {}, const BlockModes& how = {}) {
        bits.put(block.channels - 1, 2);
        return put_block(bits, block, tones, how);
    }
    std::vector<uint8_t> done(size_t at_least = 0) {
        bits.put(3, 2);
        return bits.bytes(at_least);
    }
};

// Runs `read` over what was written. All of it has to be read, and nothing more.
template <typename Read>
bool reads(const BitWriter& bits, Read&& read) {
    const std::vector<uint8_t> bytes = bits.bytes(bits.size() / 8 + 8);
    nue::legacy::atrac::BitReader in(bytes);
    return read(in) && in.left() == bytes.size() * 8 - bits.size();
}

}  // namespace atrac_test
