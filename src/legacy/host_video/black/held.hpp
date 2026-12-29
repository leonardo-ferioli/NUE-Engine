// A picture that is decoded, as far as a black one can be, and not shown yet.
#pragma once
#include "nue_legacy/host_video/decoder.hpp"

#include <optional>

namespace nue::legacy::host_video {

using Out = std::function<void(const Picture&)>;

struct Held {
    StreamInfo info;                                    // its size, from the headers that held when it came
    int64_t time = no_time;
    uint64_t user = 0;
    UnitType type = UnitType::Unknown;
    std::optional<int64_t> count;                       // its place, when the stream says one (H.264: picture order count)
};

}  // namespace nue::legacy::host_video
