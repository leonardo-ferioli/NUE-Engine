// The rule of the chip's rates written a second time, from its description and in another form: tables, powers of two and a rounding down in floating point, where the library shifts integers.
#pragma once

#include <cmath>
#include <cstdint>

namespace spu_test {

struct RateBits { int shift, step; bool decrease, exponential, inverted; };
struct RateStep { int amount; uint32_t period; };      // what a step adds, and the samples from one step to the next. 0: there is none

inline RateStep rule(const RateBits& rate, int level) {
    if (rate.shift == 31 && rate.step == 3) return {0, 0};
    static constexpr int kUp[4] = {7, 6, 5, 4}, kDown[4] = {-8, -7, -6, -5};
    // An exponential fall is a part of the level, so its sign comes from the level.
    const bool down = rate.decrease ? rate.exponential || !rate.inverted : rate.inverted;
    double amount = down ? kDown[rate.step] : kUp[rate.step];
    double period = 1;
    if (rate.shift < 11) amount *= std::pow(2.0, 11 - rate.shift);
    if (rate.shift > 11) period = std::pow(2.0, rate.shift - 11);
    if (rate.exponential && rate.decrease) amount = std::floor(amount * level / 32768.0);
    if (rate.exponential && !rate.decrease && (level >= 0x6000 || level < -0x6000)) {
        // Four times slower: smaller steps where they are large, rarer ones where they are small, half of each in between.
        if (rate.shift < 10) amount = std::floor(amount / 4);
        else if (rate.shift == 10) { amount = std::floor(amount / 2); period = 2; }
        else period *= 4;
        if (rate.shift == 30) period = 32;
        if (rate.shift == 31) period = 64;
    }
    if (period > 32768) period = 32768;
    return {int(amount), uint32_t(period)};
}

// The first sample from `now` on in which a rate with this period steps.
inline uint64_t next_step(uint64_t now, uint32_t period) {
    const uint64_t place = period / 2;
    const uint64_t in_period = now % period;
    return in_period <= place ? now - in_period + place : now - in_period + period + place;
}

inline bool falls_past_zero(const RateBits& rate, int level) {
    if (!rate.decrease) return false;
    return rate.inverted ? !rate.exponential && level >= 0 : level <= 0;
}

// The level after the sample with number `now`.
inline int follow(const RateBits& rate, int level, uint64_t now) {
    if (falls_past_zero(rate, level)) return 0;
    const RateStep step = rule(rate, level);
    if (step.period == 0 || next_step(now, step.period) != now) return level;
    const int moved = level + step.amount;
    return moved > 0x7FFF ? 0x7FFF : moved < -0x8000 ? -0x8000 : moved;
}

}  // namespace spu_test
