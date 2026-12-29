// See reverb_filter.hpp. The twenty numbers come from ares (https://github.com/ares-emulator/ares, commit 620acad1fa87ad7e04abc1994621e21932693064, ares/ps1/spu/spu.hpp), ISC licence, Copyright (c) 2004-2025
// ares team, Near et al: see licenses/ares-emulator__ares.txt. The order of the cuts and of the clip is the one measured on consoles (README.md, "Origin").
#include "reverb_filter.hpp"

namespace nue::legacy::spu {

namespace {

// The numbers at the even places, 0 to 38. The odd places are 0 but the one in the middle, 19, which is 0x4000.
constexpr int32_t kEven[20] = {-1, 2, -10, 35, -103, 266, -616, 1332, -2960, 10246, 10246, -2960, 1332, -616, 266, -103, 35, -10, 2, -1};

}  // namespace

int32_t reverb_filter_in(const int16_t in[64], uint32_t now) {
    int32_t sum = in[(now - 19) & 63];
    for (uint32_t i = 0; i < 20; ++i) sum += (in[(now - 2 * i) & 63] * kEven[i]) >> 14;
    return half_clip(sum);
}

int32_t reverb_filter_out(const int16_t out[64], uint32_t now) {
    int32_t sum = 0;
    for (uint32_t i = 0; i < 20; ++i) sum += (out[(now - 2 * i) & 63] * kEven[i]) >> 13;
    return half_clip(sum);
}

}  // namespace nue::legacy::spu
