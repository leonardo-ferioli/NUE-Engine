// A NAL unit of an annex B stream (7.3.1).
#pragma once
#include "bits/start_codes.hpp"

namespace nue::legacy::host_video::h264 {

enum NalType : uint32_t { SliceOther = 1, SlicePartA = 2, SliceIdr = 5, SequenceSet = 7, PictureSet = 8 };

struct Nal {
    uint32_t type = 0;
    bool reference = false;                             // others may be predicted from it (nal_ref_idc is not 0)
    std::span<const uint8_t> body;                      // with its escapes, without the zeros that fill up to the next start code

    bool slice() const { return type == SliceOther || type == SlicePartA || type == SliceIdr; }        // of the picture itself, not of an auxiliary one or another view
};

bool as_nal(const Section& section, Nal& out);          // false: damaged

}  // namespace nue::legacy::host_video::h264
