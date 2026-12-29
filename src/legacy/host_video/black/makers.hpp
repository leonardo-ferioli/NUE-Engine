// The two kinds of black decoder: H.264 has numbers for the order of its pictures, in the MPEGs the kinds of the pictures give it.
#pragma once
#include "nue_legacy/host_video/decoder.hpp"

namespace nue::legacy::host_video {

std::unique_ptr<Decoder> black_h264();
std::unique_ptr<Decoder> black_mpeg(Codec codec);       // Mpeg2 or DivX

}  // namespace nue::legacy::host_video
