// The sound that the disc drive decodes by itself (files of the SDK's DTKMake). A block is the ADPCM of the CD-XA standard, made for two sides: a header for each, which is
// written twice, and 28 bytes with a step of the left side in the lower half and one of the right in the upper.
//
// A step is moved down by the header's shift and added to what the last two samples let expect. These stay in 1/64 of a step, unrounded, as the drive keeps them.
#include "nue_legacy/gamecube/audio/audio.hpp"

#include <algorithm>

namespace nue::legacy::gamecube {

void decode_dtk(std::span<const uint8_t, 32> block, int32_t history[4], std::span<int16_t, 56> out) {
    static constexpr int32_t kLast[4] = {0, 60, 115, 98}, kBefore[4] = {0, 0, -52, -55};     // the standard's four filters, in 1/64
    for (int side = 0; side < 2; ++side) {
        const uint8_t header = block[side];
        const int32_t a = kLast[header >> 4 & 3], b = kBefore[header >> 4 & 3];
        const int shift = header & 15;
        int32_t last = history[side], before = history[2 + side];
        for (int i = 0; i < 28; ++i) {
            const int32_t step = int16_t(uint16_t((block[4 + i] >> 4 * side & 15) << 12)) >> shift;
            const int32_t expected = int32_t(std::clamp<int64_t>((int64_t(last) * a + int64_t(before) * b + 32) >> 6, -0x200000, 0x1FFFFF));
            before = last;
            last = step * 64 + expected;
            out[2 * i + side] = int16_t(std::clamp(last >> 6, -32768, 32767));
        }
        history[side] = last;
        history[2 + side] = before;
    }
}

}  // namespace nue::legacy::gamecube
