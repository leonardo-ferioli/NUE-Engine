#include "media/video.hpp"

#include <mutex>

namespace nue::legacy::ps4 {
namespace {
struct Choice { std::mutex mutex; MakeVideoDecoder make; };
Choice& choice() { static auto* c = new Choice; return *c; }
}  // namespace

void set_video_decoder(MakeVideoDecoder make) { std::lock_guard lock(choice().mutex); choice().make = std::move(make); }

std::unique_ptr<VideoDecoder> system::open_video(VideoCodec codec) {
    MakeVideoDecoder make;
    { std::lock_guard lock(choice().mutex); make = choice().make; }
    if (make) if (auto decoder = make(codec)) return decoder;
    return codec == VideoCodec::H264 ? create_h264() : nullptr;
}

}  // namespace nue::legacy::ps4
