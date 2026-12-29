// The envelope of a voice: attack to the top, an exponential decay to the sustain level, a sustain that goes up or down (it never just holds, unless its rate is the one that never steps), a release to zero.
#include "nue_legacy/spu/voice.hpp"

namespace nue::legacy::spu {

namespace {

constexpr int32_t kTop = 0x7FFF;

}  // namespace

void Envelope::enter(Phase phase) {
    phase_ = phase;
    Rate rate;
    switch (phase) {
    case Phase::off:
        return;
    case Phase::attack:
        rate.shift = uint8_t((adsr1_ >> 10) & 31);
        rate.step = uint8_t((adsr1_ >> 8) & 3);
        rate.exponential = (adsr1_ & 0x8000) != 0;
        break;
    case Phase::decay:
        rate.shift = uint8_t((adsr1_ >> 4) & 15);
        rate.decrease = true;
        rate.exponential = true;
        break;
    case Phase::sustain:
        rate.shift = uint8_t((adsr2_ >> 8) & 31);
        rate.step = uint8_t((adsr2_ >> 6) & 3);
        rate.decrease = (adsr2_ & 0x4000) != 0;
        rate.exponential = (adsr2_ & 0x8000) != 0;
        break;
    case Phase::release:
        rate.shift = uint8_t(adsr2_ & 31);
        rate.step = rate.shift == 31 ? 3 : 0;          // the release has no step bits: all of its bits set is the rate that never steps
        rate.decrease = true;
        rate.exponential = (adsr2_ & 0x20) != 0;
        break;
    }
    counter_.start(rate);
}

void Envelope::set(uint16_t adsr1, uint16_t adsr2) {
    adsr1_ = adsr1;
    adsr2_ = adsr2;
    enter(phase_);                                     // a new rate counts for the phase that is running
}

void Envelope::key_on() {
    level_ = 0;
    stopped_ = false;
    enter(Phase::attack);
}

void Envelope::key_off() {
    if (phase_ != Phase::off) enter(Phase::release);
}

int16_t Envelope::step() {
    if (phase_ == Phase::off) {
        level_ = 0;
        counter_.idle();
        return 0;
    }
    // The phases change before the step, by the level of the sample before. The compare with the sustain level leaves the top out: a decay to the highest sustain level still takes its first step.
    if (phase_ == Phase::attack && level_ == kTop) enter(Phase::decay);
    if (phase_ == Phase::decay && level_ != kTop && ((level_ >> 11) & 15) <= int32_t(adsr1_ & 15)) enter(Phase::sustain);
    level_ = counter_.advance(level_, -0x8000, kTop);
    if (phase_ == Phase::release && level_ == 0) phase_ = Phase::off;
    return int16_t(level_);
}

void Envelope::hold() {
    level_ = 0;
    counter_.idle();
}

}  // namespace nue::legacy::spu
