#include "h264/parameter_sets.hpp"

#include <algorithm>

namespace nue::legacy::host_video::h264 {
namespace {
uint32_t macroblocks_in_buffer(uint32_t level) {        // table A-1, MaxDpbMbs
    switch (level) {
    case 9: case 10: return 396;                        // 9 is level 1b
    case 11: return 900;
    case 12: case 13: case 20: return 2376;
    case 21: return 4752;
    case 22: case 30: return 8100;
    case 31: return 18000;
    case 32: return 20480;
    case 40: case 41: return 32768;
    case 42: return 34816;
    case 50: return 110400;
    case 51: case 52: return 184320;
    case 60: case 61: case 62: return 696320;
    default: return 0;
    }
}
}  // namespace

uint32_t frames_in_buffer(const StreamInfo& info, uint32_t constraints) {
    uint32_t level = info.level;
    if (level == 11 && (constraints & 0x10) && (info.profile == 66 || info.profile == 77 || info.profile == 88)) level = 9;       // how these three write 1b
    const uint32_t room = macroblocks_in_buffer(level), frame = info.width / 16 * (info.height / 16);
    return room == 0 || frame == 0 ? 16 : std::min(room / frame, 16u);
}

}  // namespace nue::legacy::host_video::h264
