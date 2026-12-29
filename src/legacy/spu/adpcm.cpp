// See adpcm.hpp.
#include "adpcm.hpp"

#include "nue_legacy/spu/voice.hpp"

namespace nue::legacy::spu {

void decode_adpcm(uint8_t header, const uint8_t data[2], int16_t older, int16_t old, int16_t out[4]) {
    static constexpr int32_t kOld[5] = {0, 60, 115, 98, 122}, kOlder[5] = {0, 0, -52, -55, -60};
    const unsigned shift = header & 15;
    const unsigned filter = (header >> 4) < 5 ? unsigned(header >> 4) : 0;             // the other eleven act as 0
    int32_t before = old, before_that = older;
    for (unsigned i = 0; i < 4; ++i) {
        const int32_t value = int32_t(((data[i / 2] >> (i % 2 * 4)) & 15) ^ 8) - 8;
        int32_t sample = shift <= 12 ? (value * 0x1000) >> shift : value < 0 ? -0x80 : 0;   // 13 to 15 leave the sign, eight bits down
        sample += (((before * kOld[filter]) >> 5) + ((before_that * kOlder[filter]) >> 5)) >> 1;
        out[i] = clip16(sample);
        before_that = before;
        before = out[i];
    }
}

}  // namespace nue::legacy::spu
