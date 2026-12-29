// The sines of a band, added to its samples after gain control. Those of the frame before and those of this one overlap: a frame's sines sound from its own half to the next one's.
#pragma once
#include "block.hpp"

namespace nue::legacy::atrac::plus {

struct Envelope {                                       // of a frame's sines, over both halves: 64 steps of 4 samples
    bool starts = false, stops = false;
    uint32_t start = 0, stop = 0;
};
Envelope envelope_of(const WaveGroup& now, const WaveGroup& before);

struct Sines {                                          // of one band of one channel in one frame
    const Tones* tones = nullptr;
    WaveGroup group;
    Envelope envelope;
    bool negated = false;
};
void add_sines(const Sines& before, const Sines& now, float* out);              // kBandLines samples

}  // namespace nue::legacy::atrac::plus
