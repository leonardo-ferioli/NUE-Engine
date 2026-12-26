// Who decodes video for this folder: the host program's decoder when it gave one (nue_legacy/ps4/system/media.hpp), else the layer's own.
#pragma once
#include "nue_legacy/ps4/system/media.hpp"

namespace nue::legacy::ps4::system {

std::unique_ptr<VideoDecoder> open_video(VideoCodec codec);              // video.cpp. Null: nobody can
std::unique_ptr<VideoDecoder> create_h264();                             // h264/h264.cpp (package ps4-media-h264). Null until the decoder is there

}  // namespace nue::legacy::ps4::system
