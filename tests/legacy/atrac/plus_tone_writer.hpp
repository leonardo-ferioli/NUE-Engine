// Writes the tones of ATRAC3plus in any of their modes.
#pragma once
#include "atrac3plus/block.hpp"
#include "plus_codes.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <vector>

namespace atrac_test {
namespace plus = nue::legacy::atrac::plus;

struct BandTones {                                      // of one band in one channel
    std::vector<plus::Wave> waves;
    bool starts = false, stops = false;
    uint32_t start = 0, stop = 32;
};
struct ToneSet {                                        // as the frame tells them: before channels share or exchange anything
    uint32_t bands = 0;                                 // 0: no tones
    std::array<bool, 16> shared{}, exchanged{}, negated{};
    std::array<std::array<BandTones, 16>, 2> channel{};
};
struct ToneMode {                                       // of one channel
    bool moments_copied = false;                        // the second channel's are the first one's
    uint32_t counts = 0;                                // 0 in full, 1 coded; the second channel: 2 as a difference, 3 the same
    bool downwards = false;                             // frequencies from the highest on
    bool frequency_changes = false;                     // the second channel's as differences
    uint32_t amplitudes = 0;                            // 0 in full, 1 coded; the second channel: 2 as differences, 3 the same
};

inline void put_flags(BitWriter& out, const std::array<bool, 16>& flags, uint32_t count) {
    const bool any = std::any_of(flags.begin(), flags.begin() + count, [](bool f) { return f; });
    out.flag(any);
    if (!any) return;
    const bool all = std::all_of(flags.begin(), flags.begin() + count, [](bool f) { return f; });
    out.flag(!all);
    if (all) return;
    for (uint32_t i = 0; i < count; ++i) out.flag(flags[i]);
}

// The wave of the first channel that an amplitude of the second is told against.
inline const plus::Wave* partner(const BandTones& own, const BandTones& first, size_t i) {
    size_t best = first.waves.size();
    int32_t least = 1024;
    for (size_t j = 0; j < first.waves.size(); ++j) {
        const int32_t apart = std::abs(int32_t{own.waves[i].frequency} - int32_t{first.waves[j].frequency});
        if (apart < least) best = j, least = apart;
    }
    if (least >= 8) best = i;
    return best < first.waves.size() ? &first.waves[best] : nullptr;
}

inline bool put_tones(BitWriter& out, const ToneSet& set, uint32_t channels, const std::array<ToneMode, 2>& modes) {
    const auto& code = plus_codes::tone();
    out.flag(set.bands != 0);
    if (set.bands == 0) return true;
    out.flag(true);                                     // an amplitude for each wave
    bool right = code[0].put(out, set.bands - 1);
    if (channels == 2) {
        put_flags(out, set.shared, set.bands);
        put_flags(out, set.exchanged, set.bands);
        put_flags(out, set.negated, set.bands);
    }
    const auto bits_for = [](uint32_t value) { return value == 0 ? 1u : static_cast<uint32_t>(std::bit_width(value)); };
    for (uint32_t ch = 0; ch < channels; ++ch) {
        const ToneMode& how = modes[ch];
        std::vector<uint32_t> told;
        for (uint32_t band = 0; band < set.bands; ++band)
            if (ch == 0 || !set.shared[band]) told.push_back(band);

        if (ch != 0) out.flag(how.moments_copied);
        for (uint32_t band : told) {
            const BandTones& own = set.channel[ch][band];
            if (how.moments_copied) {
                const BandTones& first = set.channel[0][band];
                right &= own.starts == first.starts && own.stops == first.stops && own.start == first.start && own.stop == first.stop;
                continue;
            }
            out.flag(own.starts);
            if (own.starts) out.put(own.start, 5);
            out.flag(own.stops);
            if (own.stops) out.put(own.stop, 5);
        }

        out.put(how.counts, ch + 1);
        for (uint32_t band : told) {
            const uint32_t count = static_cast<uint32_t>(set.channel[ch][band].waves.size()), first = static_cast<uint32_t>(set.channel[0][band].waves.size());
            if (how.counts == 0) {
                right &= count < 16;
                out.put(count, 4);
            } else if (how.counts == 1) {
                right &= code[1].put(out, count);
            } else if (how.counts == 2) {
                const int32_t by = static_cast<int32_t>(count) - static_cast<int32_t>(first);
                right &= by >= -4 && by <= 3 && code[2].put(out, static_cast<uint32_t>(by & 7));
            } else {
                right &= count == first;
            }
        }

        if (ch != 0) out.flag(how.frequency_changes);
        for (uint32_t band : told) {
            const auto &waves = set.channel[ch][band].waves, &first = set.channel[0][band].waves;
            if (waves.empty()) continue;
            if (how.frequency_changes) {
                for (size_t i = 0; i < waves.size(); ++i) {
                    const int32_t expected = first.empty() ? 0 : first[std::min(i, first.size() - 1)].frequency, by = waves[i].frequency - expected;
                    right &= by >= -128 && by <= 127 && code[6].put(out, static_cast<uint32_t>(by & 255));
                }
                continue;
            }
            if (waves.size() > 1) out.flag(how.downwards);
            if (how.downwards && waves.size() > 1) {
                out.put(waves.back().frequency, 10);
                for (size_t i = waves.size() - 1; i-- > 0;) {
                    right &= bits_for(waves[i].frequency) <= bits_for(waves[i + 1].frequency);
                    out.put(waves[i].frequency, bits_for(waves[i + 1].frequency));
                }
            } else {
                for (size_t i = 0; i < waves.size(); ++i) {
                    const uint32_t last = i != 0 ? waves[i - 1].frequency : 0, bits = last < 512 ? 10 : bits_for(1023 - last);
                    right &= last < 512 || waves[i].frequency >= 1024 - (1u << bits);
                    out.put(waves[i].frequency & ((1u << bits) - 1), bits);
                }
            }
        }

        out.put(how.amplitudes, ch + 1);
        for (uint32_t band : told) {
            const BandTones &own = set.channel[ch][band], &first = set.channel[0][band];
            for (size_t i = 0; i < own.waves.size(); ++i) {
                const uint32_t amplitude = own.waves[i].amplitude;
                const plus::Wave* like = ch != 0 ? partner(own, first, i) : nullptr;
                if (how.amplitudes == 0) out.put(amplitude, 6);
                else if (how.amplitudes == 1) right &= amplitude >= 20 && code[3].put(out, amplitude - 20);
                else if (how.amplitudes == 2) {
                    const int32_t by = static_cast<int32_t>(amplitude) - (like ? like->amplitude : 34);
                    right &= by >= -16 && by <= 15 && code[5].put(out, static_cast<uint32_t>(by & 31));
                } else {
                    right &= amplitude == (like ? like->amplitude : 32u);
                }
            }
        }
        for (uint32_t band : told)
            for (const plus::Wave& wave : set.channel[ch][band].waves) out.put(wave.phase, 5);
    }
    return right;
}

}  // namespace atrac_test
