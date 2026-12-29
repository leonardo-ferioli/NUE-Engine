// Sequence and picture parameter sets (7.3.2.1, 7.3.2.2, annex E): what they say of a film, and what is needed to read the slices that name them.
#pragma once
#include "nue_legacy/host_video/decoder.hpp"
#include "bits/bit_reader.hpp"

#include <map>
#include <memory>
#include <optional>

namespace nue::legacy::host_video::h264 {

struct Sps {
    uint32_t id = 0;
    StreamInfo info;
    bool planes_apart = false;                          // 4:4:4 as three pictures of one colour each
    bool colour_weights = true;                         // slices have weights for chroma (ChromaArrayType is not 0)
    bool frames_only = true;                            // frame_mbs_only_flag
    uint32_t frame_number_bits = 4;                     // of frame_num
    uint32_t order_type = 0;                            // pic_order_cnt_type
    uint32_t order_bits = 4;                            // of pic_order_cnt_lsb
    bool no_order_deltas = false;                       // delta_pic_order_always_zero_flag
    int32_t offset_other = 0;                           // offset_for_non_ref_pic
    int32_t offset_bottom = 0;                          // offset_for_top_to_bottom_field
    std::vector<int32_t> cycle;                         // offset_for_ref_frame
};

struct Pps {
    uint32_t id = 0, sps = 0;
    bool order_of_bottom = false;                       // bottom_field_pic_order_in_frame_present_flag
    uint32_t references[2] = {1, 1};                    // of the lists, where a slice does not say otherwise
    bool weighted = false;                              // P and SP slices bring weights
    uint32_t weighted_b = 0;                            // 1: B slices do
    bool redundant = false;                             // slices say whether they are a spare copy
};

// false: damaged or cut. They read what lies after the byte with the type.
bool read_sps(std::span<const uint8_t> body, Sps& out);
bool read_pps(std::span<const uint8_t> body, Pps& out);

// Annex E: aspect ratio, colours, timing. The number of pictures that wait, when it is there.
void read_vui(BitReader& r, StreamInfo& info, std::optional<uint32_t>& reorder);

// MaxDpbFrames of A.3.1: the pictures a decoder of this level has room for. A level that does not exist has room for 16.
uint32_t frames_in_buffer(const StreamInfo& info, uint32_t constraints);

// The sets of a stream so far. A later one with the same number takes the place of the first; pictures that began with the old one keep it.
struct Sets {
    std::map<uint32_t, std::shared_ptr<const Sps>> sps;
    std::map<uint32_t, Pps> pps;
    std::shared_ptr<const Sps> newest;                  // null: none yet

    bool add_sps(std::span<const uint8_t> body);        // false: damaged, and the old one stays
    bool add_pps(std::span<const uint8_t> body);
};

}  // namespace nue::legacy::host_video::h264
