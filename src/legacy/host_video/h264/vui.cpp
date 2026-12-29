#include "h264/parameter_sets.hpp"

#include "bits/ratio.hpp"

namespace nue::legacy::host_video::h264 {
namespace {
void read_aspect(BitReader& r, StreamInfo& info) {      // table E-1
    static constexpr uint8_t kShapes[17][2] = {{0, 0}, {1, 1}, {12, 11}, {10, 11}, {16, 11}, {40, 33}, {24, 11}, {20, 11}, {32, 11}, {80, 33}, {18, 11}, {15, 11}, {64, 33},
                                               {160, 99}, {4, 3}, {3, 2}, {2, 1}};
    const uint32_t shape = r.bits(8);
    if (shape == 255) {                                 // Extended_SAR; a zero in either means that nothing is said
        const uint32_t width = r.bits(16), height = r.bits(16);
        set_ratio(width, height, info.sample_width, info.sample_height);
    } else if (shape < 17) {                            // the others are reserved
        info.sample_width = kShapes[shape][0];
        info.sample_height = kShapes[shape][1];
    }
}

void read_colours(BitReader& r, StreamInfo& info) {
    r.skip(3);                                          // video_format: PAL, NTSC...
    info.full_range = r.flag();
    if (!r.flag()) return;
    info.colour_primaries = r.bits(8);
    info.transfer = r.bits(8);
    info.matrix = r.bits(8);
}

void read_timing(BitReader& r, StreamInfo& info) {
    const uint32_t units = r.bits(32), scale = r.bits(32);
    info.fixed_rate = r.flag();
    set_ratio(scale, uint64_t(units) * 2, info.rate_numerator, info.rate_denominator);        // a tick is as long as a field
}

void skip_hrd(BitReader& r) {                           // E.1.2
    const uint32_t count = r.ue_to(31) + 1;
    r.skip(8);                                          // bit_rate_scale, cpb_size_scale
    for (uint32_t i = 0; i < count && r.ok(); ++i) {
        r.ue();
        r.ue();
        r.flag();
    }
    r.skip(20);                                         // the lengths of four numbers that SEI messages use
}
}  // namespace

void read_vui(BitReader& r, StreamInfo& info, std::optional<uint32_t>& reorder) {
    if (r.flag()) read_aspect(r, info);
    if (r.flag()) r.flag();                             // overscan
    if (r.flag()) read_colours(r, info);
    if (r.flag()) {                                     // where the samples of chroma lie
        r.ue();
        r.ue();
    }
    if (r.flag()) read_timing(r, info);
    const bool nal = r.flag();
    if (nal) skip_hrd(r);
    const bool vcl = r.flag();
    if (vcl) skip_hrd(r);
    if (nal || vcl) r.flag();                           // low_delay_hrd_flag
    r.flag();                                           // pic_struct_present_flag
    if (!r.flag()) return;                              // bitstream_restriction_flag
    r.flag();                                           // motion_vectors_over_pic_boundaries_flag
    for (int i = 0; i < 4; ++i) r.ue();                 // sizes of pictures and macroblocks, lengths of motion vectors
    reorder = r.ue_to(16);                              // max_num_reorder_frames
    r.ue();                                             // max_dec_frame_buffering
}

}  // namespace nue::legacy::host_video::h264
