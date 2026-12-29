#include "dequantise.hpp"
#include "shapes.hpp"
#include "tables.hpp"
#include <algorithm>
#include <cmath>

namespace nue::legacy::atrac::plus {
namespace {
// How loud the noise is, in 32nds, for the levels 0 to 14.
constexpr std::array<uint8_t, kNoiseOff> kNoiseLoudness = {127, 101, 80, 64, 51, 40, 32, 25, 20, 16, 13, 10, 8, 6, 5};

// Gain control lifts quiet moments; noise that was put into the lines would come out that much louder there. So it is made weaker by the strongest lift there is.
int32_t strongest_lift(const GainCurve& now, const GainCurve& before) {
    const int32_t neutral = static_cast<int32_t>(kGainAtrac3plus.neutral), first = now.points != 0 ? neutral - now.level[0] : 0;
    int32_t lift = 0;
    for (uint32_t i = 0; i < before.points; ++i) lift = std::max(lift, first + neutral - before.level[i]);
    for (uint32_t i = 0; i < now.points; ++i) lift = std::max(lift, neutral - now.level[i]);
    return lift;
}

// Coarsely quantised zones sound hollow; noise below the size of a quantisation step fills them.
void add_noise(const Channel& channel, const Channel& teller, const Channel& teller_before, uint32_t used_zones, uint32_t band, uint32_t from, float* lines) {
    const uint32_t level = teller.noise[kNoiseGroup[band]];
    if (level == kNoiseOff) return;
    const float loudness = std::ldexp(static_cast<float>(kNoiseLoudness[level]), -5 - strongest_lift(teller.gain[band], teller_before.gain[band]));
    for (uint32_t zone = 2; zone < used_zones; ++zone) {                        // never in the two lowest
        const uint32_t begin = kZoneEdge[zone], end = kZoneEdge[zone + 1], word_length = channel.word_length[zone];
        if (begin / kBandLines != band || word_length == 0) continue;
        const float size = std::ldexp(scale(channel.scale_factor[zone]) * quantum(word_length) * loudness, -static_cast<int>(word_length) - 15);
        for (uint32_t i = begin; i < end; ++i) lines[i] += static_cast<float>(kNoise[(from + i - begin) & 1023]) * size;
    }
}
}  // namespace

void dequantise(const Block& now, const Block& before, std::array<Lines, 2>& out) {
    for (uint32_t ch = 0; ch < now.channels; ++ch) out[ch].fill(0.0f);
    if (now.muted) return;

    uint32_t seed = 0;                                                          // where in the noise a frame begins depends on its scale factors
    for (uint32_t ch = 0; ch < now.channels; ++ch)
        for (uint32_t zone = 0; zone < now.used_zones; ++zone) seed += now.channel[ch].scale_factor[zone];

    for (uint32_t ch = 0; ch < now.channels; ++ch) {
        const Channel& channel = now.channel[ch];
        for (uint32_t zone = 0; zone < now.used_zones; ++zone) {
            const uint32_t word_length = channel.word_length[zone];
            if (word_length == 0) continue;
            const float step = scale(channel.scale_factor[zone]) * quantum(word_length);
            for (uint32_t i = kZoneEdge[zone]; i < kZoneEdge[zone + 1]; ++i) out[ch][i] = static_cast<float>(channel.line[i]) * step;
        }
        for (uint32_t band = 0; band < now.coded_bands; ++band) {
            const uint32_t teller = now.swapped[band] ? 1 - ch : ch;            // the channel that these lines will belong to says how much noise they get
            add_noise(channel, now.channel[teller], before.channel[teller], now.used_zones, band, (seed + band * kBandLines) & 0x3FC, out[ch].data());
        }
    }
    for (uint32_t band = 0; band < now.coded_bands; ++band) {
        const uint32_t begin = band * kBandLines, end = begin + kBandLines;
        if (now.swapped[band]) std::swap_ranges(out[0].begin() + begin, out[0].begin() + end, out[1].begin() + begin);
        if (now.negated[band])
            for (uint32_t i = begin; i < end; ++i) out[1][i] = -out[1][i];
    }
}

}  // namespace nue::legacy::atrac::plus
