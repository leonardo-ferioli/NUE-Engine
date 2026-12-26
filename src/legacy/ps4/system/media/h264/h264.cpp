// H.264 for movies. Package ps4-media-h264: until it is written nobody decodes it here.
#include "media/video.hpp"

namespace nue::legacy::ps4::system {

std::unique_ptr<VideoDecoder> create_h264() { return nullptr; }

}  // namespace nue::legacy::ps4::system
