// The noise generator: a 16-bit shift register whose new bit is the parity of four of its bits, inverted, so that it goes through every value but 0xFFFF before it repeats, after 65535 clocks.
#include "nue_legacy/spu/voice.hpp"

namespace nue::legacy::spu {

int16_t Noise::step() {
    // The period of the clock is 0x20000 >> shift samples. It has eight places: the shift register moves on the four even ones, and `step` of the odd ones besides.
    static constexpr uint8_t kPlaces[4] = {0x55, 0x57, 0x77, 0x7F};
    const uint32_t now = timer_++;
    const unsigned shift = clock_ >> 2;
    if (shift < 15) {                                  // at 15 a period is four samples: there is a clock on each, and no place for more
        const uint32_t eighth = uint32_t(0x4000) >> shift;
        if ((now & (eighth - 1)) != 0 || ((kPlaces[clock_ & 3] >> ((now / eighth) & 7)) & 1) == 0) return level_;
    }
    const uint32_t bits = uint16_t(level_);
    const uint32_t parity = ((bits >> 15) ^ (bits >> 12) ^ (bits >> 11) ^ (bits >> 10) ^ 1) & 1;
    level_ = int16_t(uint16_t((bits << 1) | parity));
    return level_;
}

}  // namespace nue::legacy::spu
