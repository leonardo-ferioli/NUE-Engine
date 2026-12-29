// Tones: sines that the encoder took out of the bands before it transformed them, because a pure tone costs a transform many lines. Up to 48 in a block; each has a frequency, an
// amplitude and a phase, and each band says when its sines set in and end.
#include "block.hpp"
#include "tables.hpp"
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <utility>

namespace nue::legacy::atrac::plus {
namespace {
enum : uint32_t { kBandCount, kWaveCount, kWaveCountChange, kAmplitude, kAmplitudeOfBand, kAmplitudeChange, kFrequencyChange };
uint32_t code(BitReader& in, uint32_t which) { return codes().tone[which].read(in); }
uint32_t bits_for(uint32_t value) { return static_cast<uint32_t>(std::bit_width(value | 1)); }

// One channel of the block while its tones are read.
struct Reader {
    BitReader& in;
    std::array<Wave, kWaves>& wave;                     // of the whole block
    const std::array<WaveGroup, kBands>& first;         // the first channel's groups
    std::array<WaveGroup, kBands>& own;
    const std::array<bool, kBands>& told;               // bands that this channel tells
    uint32_t ch, bands;

    template <typename Act>
    void each(Act&& act) {
        for (uint32_t band = 0; band < bands; ++band)
            if (told[band]) act(own[band], first[band]);
    }

    void moments() {
        const bool copied = ch != 0 && in.flag();
        each([&](WaveGroup& group, const WaveGroup& other) {
            if (copied) {
                group.starts = other.starts, group.stops = other.stops;
                group.start = other.start, group.stop = other.stop;
                return;
            }
            group.starts = in.flag();
            group.start = static_cast<uint8_t>(group.starts ? in.take(5) : 0);
            group.stops = in.flag();
            group.stop = static_cast<uint8_t>(group.stops ? in.take(5) : 32);
        });
    }

    bool counts(uint32_t& used) {
        const uint32_t mode = in.take(ch + 1);
        bool right = true;
        each([&](WaveGroup& group, const WaveGroup& other) {
            uint32_t count = other.count;
            if (mode == 0) count = in.take(4);
            else if (mode == 1) count = code(in, kWaveCount);
            else if (mode == 2) count = static_cast<uint32_t>(static_cast<int32_t>(other.count) + signed_bits(code(in, kWaveCountChange), 3)) & 15;
            if (used + count > kWaves) {
                right = false;
                count = 0;
            }
            group.count = static_cast<uint8_t>(count);
            group.first = static_cast<uint8_t>(used);
            used += count;
        });
        return right;
    }

    void frequencies() {
        const bool against_first = ch != 0 && in.flag();
        each([&](WaveGroup& group, const WaveGroup& other) {
            Wave* waves = &wave[group.first];
            const uint32_t count = group.count;
            if (count == 0) return;
            if (against_first) {
                for (uint32_t i = 0; i < count; ++i) {                          // against the wave in the same place, or the last one there is
                    const int32_t expected = other.count != 0 ? wave[other.first + std::min<uint32_t>(i, other.count - 1u)].frequency : 0;
                    waves[i].frequency = static_cast<uint16_t>((expected + signed_bits(code(in, kFrequencyChange), 8)) & 1023);
                }
            } else if (count > 1 && in.flag()) {                                // from the highest down: each needs no more bits than the one before
                uint32_t last = in.take(10);
                waves[count - 1].frequency = static_cast<uint16_t>(last);
                for (uint32_t i = count - 1; i-- > 0;) {
                    last = in.take(bits_for(last));
                    waves[i].frequency = static_cast<uint16_t>(last);
                }
            } else {                                                            // from the lowest up: above 512 only the part up to 1023 is told
                uint32_t last = 0;
                for (uint32_t i = 0; i < count; ++i) {
                    if (last < 512) {
                        last = in.take(10);
                    } else {
                        const uint32_t bits = bits_for(1023 - last);
                        last = 1024 - (1u << bits) + in.take(bits);
                    }
                    waves[i].frequency = static_cast<uint16_t>(last);
                }
            }
        });
    }

    // The first channel's wave that a wave of the second one is told against: the nearest in frequency if it is near, else the one in the same place.
    const Wave* partner(const WaveGroup& group, const WaveGroup& other, uint32_t i) const {
        uint32_t best = i, distance = 8;
        for (uint32_t j = 0; j < other.count; ++j) {
            const int32_t apart = std::abs(int32_t{wave[group.first + i].frequency} - int32_t{wave[other.first + j].frequency});
            if (static_cast<uint32_t>(apart) < distance) {
                distance = static_cast<uint32_t>(apart);
                best = j;
            }
        }
        return best < other.count ? &wave[other.first + best] : nullptr;
    }

    void amplitudes() {
        const uint32_t mode = in.take(ch + 1);
        each([&](WaveGroup& group, const WaveGroup& other) {
            for (uint32_t i = 0; i < group.count; ++i) {
                uint32_t amplitude;
                if (mode == 0) {
                    amplitude = in.take(6);
                } else if (mode == 1) {
                    amplitude = code(in, kAmplitude) + 20;
                } else {
                    const Wave* like = partner(group, other, i);
                    if (mode == 3) amplitude = like ? like->amplitude : 32;
                    else amplitude = static_cast<uint32_t>((like ? like->amplitude : 34) + signed_bits(code(in, kAmplitudeChange), 5)) & 63;
                }
                wave[group.first + i].amplitude = static_cast<uint8_t>(amplitude);
            }
        });
    }

    void phases() {
        each([&](WaveGroup& group, const WaveGroup&) {
            for (uint32_t i = 0; i < group.count; ++i) wave[group.first + i].phase = static_cast<uint8_t>(in.take(5));
        });
    }
};
}  // namespace

bool read_tones(BitReader& in, Block& block) {
    block.tones = {};
    for (Channel& channel : block.channel) channel.waves.fill({});
    if (!in.flag()) return true;
    // The other way to tell amplitudes: one for each band and an index for each sine (kAmplitudeOfBand is its code). Where in the frame the indices stand is not known: nobody has
    // written about a file that has them. Such a frame counts as damaged.
    if (!in.flag()) return false;
    const uint32_t bands = code(in, kBandCount) + 1;

    std::array<bool, kBands> shared{}, exchanged{}, told{};
    if (block.channels == 2) {
        read_band_flags(in, shared, bands);
        read_band_flags(in, exchanged, bands);
        read_band_flags(in, block.tones.negated, bands);
    }
    uint32_t used = 0;
    for (uint32_t ch = 0; ch < block.channels; ++ch) {
        for (uint32_t band = 0; band < bands; ++band) told[band] = ch == 0 || !shared[band];
        Reader reader{in, block.tones.wave, block.channel[0].waves, block.channel[ch].waves, told, ch, bands};
        reader.moments();
        if (!reader.counts(used)) return false;
        reader.frequencies();
        reader.amplitudes();
        reader.phases();
    }
    for (uint32_t band = 0; band < bands; ++band) {
        if (shared[band]) block.channel[1].waves[band] = block.channel[0].waves[band];
        if (exchanged[band]) std::swap(block.channel[0].waves[band], block.channel[1].waves[band]);
    }
    return true;
}

}  // namespace nue::legacy::atrac::plus
