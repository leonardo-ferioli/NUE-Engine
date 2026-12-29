// The step rule of the chip's envelopes and volume sweeps. A rate is a step of 4 to 8 units (7 - step upwards, its complement downwards) that a small shift makes larger and a large shift makes rarer: below 11 the
// step doubles with every shift less, above 11 the wait between two steps doubles with every shift more. The rules follow measurements on consoles that are described in psx-spx (README.md, "Origin").
#include "nue_legacy/spu/voice.hpp"

namespace nue::legacy::spu {

namespace {

constexpr int32_t kKnee = 0x6000;                      // an "exponential" rise is a linear one that is four times slower from here on

}  // namespace

int32_t RateCounter::advance(int32_t level, int32_t low, int32_t high) {
    const uint32_t now = wait_++;
    const auto kept = [&](int32_t value) { return value < low ? low : value > high ? high : value; };

    // A fall that is at zero or past it ends there, at any rate, also at the one that never steps.
    if (rate_.decrease && (inverted_ ? !rate_.exponential && level >= 0 : level <= 0)) return kept(0);
    if (rate_.shift >= 31 && rate_.step >= 3) return kept(level);          // all bits set: never

    const bool down = (rate_.decrease && rate_.exponential) || rate_.decrease != inverted_;
    int32_t step = 7 - int32_t(rate_.step & 3);
    if (down) step = ~step;                                                 // -8 to -5
    if (rate_.shift < 11) step *= int32_t(1) << (11 - rate_.shift);
    unsigned wait = rate_.shift > 11 ? unsigned(rate_.shift) - 11 : 0;      // a step every 1 << wait samples

    if (rate_.exponential && !rate_.decrease && (level >= kKnee || level < -kKnee)) {
        if (rate_.shift >= 30) wait = unsigned(rate_.shift) - 25;           // the slowest two overflow: every 32 and every 64 samples
        else if (rate_.shift >= 11) wait += 2;
        else if (rate_.shift == 10) { step >>= 1; wait = 1; }
        else step >>= 2;
    } else if (rate_.exponential && rate_.decrease) {
        step = (step * level) >> 15;
    }
    if (wait > 15) wait = 15;                                               // what steps at all does so every 32768 samples

    const uint32_t period = uint32_t(1) << wait;
    if ((now & (period - 1)) != period / 2) return kept(level);
    return kept(level + step);
}

}  // namespace nue::legacy::spu
