// The two bytes that describe an ATRAC3plus stream outside of RIFF files: three bits for the sample rate, three for the channels, ten for the size of a frame.
#include "nue_legacy/atrac/atrac.hpp"
#include <array>

namespace nue::legacy::atrac {

bool parse_parameters(uint16_t parameters, Stream& out) {
    static constexpr std::array<uint32_t, 3> kRate = {32000, 44100, 48000};
    static constexpr std::array<uint8_t, 8> kChannels = {0, 1, 2, 3, 4, 6, 7, 8};
    const uint32_t rate = parameters >> 13, channels = kChannels[(parameters >> 10) & 7];
    if (rate >= kRate.size() || channels == 0) return false;
    out = {};
    out.codec = Codec::Atrac3plus;
    out.rate = kRate[rate];
    out.channels = channels;
    out.frame_bytes = ((parameters & 1023u) + 1) * 8;
    return true;
}

}  // namespace nue::legacy::atrac
