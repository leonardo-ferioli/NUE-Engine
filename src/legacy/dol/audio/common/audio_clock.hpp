// The clock of the consoles' sound against the time base. It is made from the video clock: 54 MHz / 1124 on the GameCube, which is 48,043 Hz, and 54 MHz / 1125 on the Wii,
// which is 48,000 Hz; "32 kHz" is two thirds of that. Both divide the same crystal as the time base, so a frame lasts a fixed number of ticks (843, or 1264.5), and a game
// that measures one against the other always gets the same.
#pragma once
#include <cstdint>
#include <numeric>

namespace nue::legacy::dol::audio {

struct FramePeriod { uint64_t ticks = 1, frames = 1; };             // `frames` last exactly `ticks`

// `clock_rate`: ticks of the time base in a second, 40,500,000 on the GameCube and 60,750,000 on the Wii. `nominal`: 32000 or 48000.
inline FramePeriod frame_period(uint64_t clock_rate, uint32_t nominal) {
    const uint64_t divisor = clock_rate > 50000000 ? 1125 : 1124;
    const uint64_t ticks = clock_rate * divisor * (nominal < 40000 ? 3 : 2), frames = 2 * 54000000ull;
    const uint64_t common = std::gcd(ticks, frames);
    return {ticks / common, frames / common};
}
inline uint64_t ticks_of(const FramePeriod& p, uint64_t frames) { return (frames * p.ticks + p.frames - 1) / p.frames; }      // the first tick at which they are over
inline uint64_t frames_in(const FramePeriod& p, uint64_t ticks) { return ticks * p.frames / p.ticks; }

}  // namespace nue::legacy::dol::audio
