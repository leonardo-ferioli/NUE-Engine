#include "block.hpp"

namespace nue::legacy::atrac::plus {
namespace {
uint32_t band_of(uint32_t zone) { return kZoneEdge[zone] / kBandLines; }
}  // namespace

void read_band_flags(BitReader& in, std::array<bool, kBands>& flags, uint32_t count) {
    flags.fill(false);
    if (!in.flag()) return;
    const bool each = in.flag();
    for (uint32_t band = 0; band < count; ++band) flags[band] = !each || in.flag();
}

bool read_block(BitReader& in, Block& block) {
    block.zones = in.take(5) + 1;
    if (block.zones > 28 && block.zones < kZones) return false;                 // the three highest zones come together or not at all
    block.muted = in.flag();

    for (uint32_t ch = 0; ch < block.channels; ++ch)
        if (!read_word_lengths(in, block, ch)) return false;
    block.used_zones = block.zones;
    while (block.used_zones != 0 && block.channel[0].word_length[block.used_zones - 1] == 0 &&
           (block.channels == 1 || block.channel[1].word_length[block.used_zones - 1] == 0))
        --block.used_zones;
    block.bands = band_of(block.zones - 1) + 1;
    block.coded_bands = block.used_zones != 0 ? band_of(block.used_zones - 1) + 1 : 0;

    bool all_tables = false;
    if (block.used_zones != 0) {
        for (uint32_t ch = 0; ch < block.channels; ++ch)
            if (!read_scale_factors(in, block, ch)) return false;
        all_tables = in.flag();
        for (uint32_t ch = 0; ch < block.channels; ++ch)
            if (!read_code_tables(in, block, ch, all_tables)) return false;
    }
    for (uint32_t ch = 0; ch < block.channels; ++ch) read_spectrum(in, block, ch, all_tables);

    if (block.channels == 2) {
        read_band_flags(in, block.swapped, block.coded_bands);
        read_band_flags(in, block.negated, block.coded_bands);
    }
    for (uint32_t ch = 0; ch < block.channels; ++ch) read_band_flags(in, block.channel[ch].steep, block.bands);
    for (uint32_t ch = 0; ch < block.channels; ++ch)
        if (!read_gain(in, block, ch)) return false;
    if (!read_tones(in, block)) return false;

    // A level and the number of a table for noise over the whole spectrum. What the codec does with it is not known; FFmpeg reads over it as well.
    if (in.flag()) in.skip(8);
    return true;
}

}  // namespace nue::legacy::atrac::plus
