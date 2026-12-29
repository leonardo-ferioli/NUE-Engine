#include "synthesis.hpp"
#include <algorithm>

namespace nue::legacy::atrac::plus {

void BlockSynthesis::run(const Block& now, const Block& before, std::array<Lines, 2>& out) {
    std::array<Lines, 2> lines;
    dequantise(now, before, lines);
    for (uint32_t ch = 0; ch < now.channels; ++ch) {
        Channel& own = channel_[ch];
        const plus::Channel &told = now.channel[ch], &told_before = before.channel[ch];
        Lines bands{};
        for (uint32_t band = 0; band < now.bands; ++band) {
            const uint32_t at = band * kBandLines;
            std::array<float, 2 * kBandLines> windowed;
            band_to_time(&lines[ch][at], band % 2 != 0, told_before.steep[band], told.steep[band], windowed.data());
            overlap(kGainAtrac3plus, told_before.gain[band], told.gain[band], windowed.data(), &own.tail[at], &bands[at], kBandLines);

            Sines old_sines{&before.tones, told_before.waves[band], own.envelope[band], ch != 0 && before.tones.negated[band]};
            Sines new_sines{&now.tones, told.waves[band], {}, ch != 0 && now.tones.negated[band]};
            if (old_sines.group.count != 0 || new_sines.group.count != 0) {
                new_sines.envelope = envelope_of(new_sines.group, old_sines.group);
                add_sines(old_sines, new_sines, &bands[at]);
            }
            own.envelope[band] = new_sines.envelope;
        }
        // Bands above the frame's last zone are silent at once.
        std::fill(own.tail.begin() + now.bands * kBandLines, own.tail.end(), 0.0f);
        std::fill(own.envelope.begin() + now.bands, own.envelope.end(), Envelope{});
        own.joiner.run(bands.data(), out[ch].data());
    }
}

}  // namespace nue::legacy::atrac::plus
