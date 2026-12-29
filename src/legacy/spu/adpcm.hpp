// Four samples of a 16-byte ADPCM block, as the sound chip makes them. NUE's own decoder (nue_adpcm_psx_decode_frame) rounds the sum of the two predictor products once; the chip cuts each of them to one bit more
// than the result, and then their sum. The difference is one unit at a time, but it goes round in the predictor: after a few blocks the two are tens of units apart, and a loop does not come out the same.
#pragma once

#include <cstdint>

namespace nue::legacy::spu {

// `header`: the shift in bits 0-3, the filter in 4-7. `data`: two bytes, the low half of the first one is the first sample. `older`, `old`: the two samples before these.
void decode_adpcm(uint8_t header, const uint8_t data[2], int16_t older, int16_t old, int16_t out[4]);

}  // namespace nue::legacy::spu
