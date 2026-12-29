#include "tone_synthesis.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace nue::legacy::atrac::plus {
namespace {
constexpr uint32_t kCircle = 2048, kHalf = 32;          // steps of a full circle; envelope steps in half a frame

struct Curves {
    std::array<float, kCircle> sine;
    std::array<float, 2 * kBandLines> fade;             // rises over the first half and falls over the second
    std::array<float, 64> amplitude;
    Curves() {
        for (uint32_t i = 0; i < kCircle; ++i) sine[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * i / kCircle));
        for (uint32_t i = 0; i < fade.size(); ++i) fade[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / fade.size()));
        for (uint32_t i = 0; i < amplitude.size(); ++i) amplitude[i] = std::exp2((static_cast<float>(i) - 3.0f) / 4.0f);
    }
};
const Curves& curves() {
    static const Curves all;
    return all;
}

// One half of the time that a frame's sines sound: the second one when they are the frame before's.
void make_sines(const Sines& from, bool second_half, float* out) {
    const Curves& curve = curves();
    std::fill_n(out, kBandLines, 0.0f);
    for (uint32_t i = 0; i < from.group.count; ++i) {
        const Wave& wave = from.tones->wave[from.group.first + i];
        const float amplitude = from.negated ? -curve.amplitude[wave.amplitude] : curve.amplitude[wave.amplitude];
        uint32_t at = wave.phase * (kCircle / 32) - (second_half ? 0 : kBandLines * wave.frequency);    // the phase is told for the middle
        for (uint32_t t = 0; t < kBandLines; ++t, at += wave.frequency) out[t] += curve.sine[at % kCircle] * amplitude;
    }

    // Where the sines set in and end, a fade of four samples instead of the long one between two frames.
    const uint32_t first_step = second_half ? kHalf : 0;
    const Envelope& envelope = from.envelope;
    if (envelope.starts && envelope.start > first_step && envelope.start < first_step + kHalf) {
        float* at = out + 4 * (envelope.start - first_step);
        std::fill(out, at, 0.0f);
        if (!envelope.stops || envelope.start != envelope.stop)
            for (uint32_t i = 0; i < 4; ++i) at[i] *= curve.fade[32 * i];
    }
    if (envelope.stops && envelope.stop >= first_step && envelope.stop < first_step + kHalf) {
        float* at = out + 4 * (envelope.stop - first_step);
        for (uint32_t i = 0; i < 4; ++i) at[i] *= curve.fade[96 - 32 * i];
        std::fill(at + 4, out + kBandLines, 0.0f);
    }
}
}  // namespace

// The frame tells the moments of its second half; those of its first half came with the frame before.
Envelope envelope_of(const WaveGroup& now, const WaveGroup& before) {
    Envelope out;
    if (now.starts && now.start < now.stop) {
        out.starts = true;
        out.start = now.start + kHalf;
    } else if (before.starts) {
        out.starts = true;
        out.start = before.start;
    }
    if (before.stops && before.stop >= out.start) {
        out.stops = true;
        out.stop = before.stop;
    } else {
        out.stops = now.stops;
        out.stop = now.stops ? now.stop + kHalf : 2 * kHalf;
    }
    return out;
}

void add_sines(const Sines& before, const Sines& now, float* out) {
    const Curves& curve = curves();
    // The old sines sound in the second half of their time if they have not ended before it, the new ones in the first half of theirs if they set in there.
    const bool old_sounds = before.group.count != 0 && before.envelope.stop >= kHalf, new_sounds = now.group.count != 0 && now.envelope.start < kHalf;
    std::array<float, kBandLines> part;
    if (old_sounds) {
        make_sines(before, true, part.data());
        const bool fades = new_sounds || !before.envelope.stops;
        for (uint32_t i = 0; i < kBandLines; ++i) out[i] += fades ? part[i] * curve.fade[kBandLines + i] : part[i];
    }
    if (new_sounds) {
        make_sines(now, false, part.data());
        const bool fades = old_sounds || !now.envelope.starts;
        for (uint32_t i = 0; i < kBandLines; ++i) out[i] += fades ? part[i] * curve.fade[i] : part[i];
    }
}

}  // namespace nue::legacy::atrac::plus
