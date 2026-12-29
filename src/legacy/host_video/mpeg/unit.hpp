// What the headers of one unit of MPEG-1, MPEG-2 or MPEG-4 part 2 say.
#pragma once
#include "nue_legacy/host_video/decoder.hpp"

namespace nue::legacy::host_video::mpeg {

enum Fields : uint32_t { TopField = 1, BottomField = 2, WholeFrame = 3 };       // as picture_structure has them

struct Unit {
    bool anything = false;                              // there was a start code
    bool damaged = false;
    bool sized = false;                                 // `info` was in it
    StreamInfo info;
    UnitType type = UnitType::Unknown;                  // of its picture; Unknown: it has none
    uint32_t fields = WholeFrame;                       // those of the picture that are in it
    uint32_t number = 0;                                // temporal_reference, the same for the two fields of a frame
};

Unit read_unit_mpeg2(std::span<const uint8_t> unit);
Unit read_unit_mpeg4(std::span<const uint8_t> unit);

}  // namespace nue::legacy::host_video::mpeg
