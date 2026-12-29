// A volume register: a fixed level, or a sweep with the same rates as the envelopes, which can also run on the negative side (the phase bit), where the sound is inverted.
#include "nue_legacy/spu/voice.hpp"

namespace nue::legacy::spu {

void Volume::set(uint16_t value) {
    register_ = value;
    sweep_ = (value & 0x8000) != 0;
    if (!sweep_) {
        level_ = int16_t(uint16_t(value << 1));
        return;
    }
    level_ = stepped_;
    Rate rate;
    rate.shift = uint8_t((value >> 2) & 31);
    rate.step = uint8_t(value & 3);
    rate.decrease = (value & 0x2000) != 0;
    rate.exponential = (value & 0x4000) != 0;
    counter_.start(rate, (value & 0x1000) != 0);
}

void Volume::step() {
    if (sweep_) level_ = counter_.advance(level_, -0x8000, 0x7FFF);
    else counter_.idle();
    stepped_ = level_;
}

}  // namespace nue::legacy::spu
