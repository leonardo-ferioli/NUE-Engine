// The two filters between the output rate and the reverb unit's half of it: one of 39 numbers on the way in, and the same one on the way out over samples with a silent one between them.
#pragma once

#include <cstdint>

namespace nue::legacy::spu {

// x >> 1, kept in 16 bits: how the reverb ends a sum of products, each of which kept one bit more than the result.
inline int32_t half_clip(int32_t x) { x >>= 1; return x < -32768 ? -32768 : x > 32767 ? 32767 : x; }

// The input at half the rate. `in` holds the last 64 samples by their number modulo 64, `now` is the number of the newest.
int32_t reverb_filter_in(const int16_t in[64], uint32_t now);
// The output for sample `now`, in which this side of the unit made a sample. `out` holds what the unit gave, by the number of the output sample that it was made in: every second place.
int32_t reverb_filter_out(const int16_t out[64], uint32_t now);

}  // namespace nue::legacy::spu
