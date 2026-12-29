// The place of a picture among those of its film (8.2.1): pictures are shown by their count, which the stream writes in one of three ways.
#pragma once
#include "h264/slice.hpp"

namespace nue::legacy::host_video::h264 {

class PictureOrder {
public:
    // Of a frame or of one field. Every picture has to go through it, in the order of the stream. nullopt: beyond 32 bits, which only damage is.
    std::optional<int64_t> next(const Slice& slice);
    void reset() { *this = PictureOrder(); }

private:
    struct Counts { int64_t top, bottom; };
    Counts from_low_bits(const Slice& slice);           // type 0
    Counts from_frame_numbers(const Slice& slice);      // types 1 and 2
    int64_t frame_number(const Slice& slice);           // over all pictures since the last IDR picture

    int64_t high_ = 0, low_ = 0;                        // of the last picture that others refer to
    int64_t offset_ = 0;                                // FrameNumOffset and frame_num of the last picture
    uint32_t number_ = 0;
};

}  // namespace nue::legacy::host_video::h264
