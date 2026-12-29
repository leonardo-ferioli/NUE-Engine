#include "h264/parameter_sets.hpp"

#include "bits/limits.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::host_video::h264 {
namespace {
constexpr uint32_t kMostOfASide = 1055;                 // macroblocks: the root of eight times the most of a picture (A.3.1)

bool says_chroma_format(uint32_t profile) {
    switch (profile) {
    case 44: case 83: case 86: case 100: case 110: case 118: case 122: case 128: case 134: case 135: case 138: case 139: case 244: return true;
    default: return false;
    }
}

bool only_intra(uint32_t profile, uint32_t constraints) {                       // E.2.1, max_num_reorder_frames: nothing waits in these
    if (!(constraints & 0x10)) return false;            // constraint_set3_flag
    switch (profile) {
    case 44: case 86: case 100: case 110: case 122: case 244: return true;
    default: return false;
    }
}

void skip_scaling_list(BitReader& r, uint32_t size) {   // 7.3.2.1.1.1
    int32_t last = 8;
    for (uint32_t i = 0; i < size && r.ok(); ++i) {
        const int32_t delta = r.se();
        if (delta < -128 || delta > 127) return r.fail();
        const int32_t scale = (last + delta + 256) % 256;
        if (scale == 0) return;                         // the rest repeats the last one (or is the standard's own list): no more bits
        last = scale;
    }
}

void read_order(BitReader& r, Sps& s) {
    s.frame_number_bits = r.ue_to(12) + 4;
    s.order_type = r.ue_to(2);
    if (s.order_type == 0) s.order_bits = r.ue_to(12) + 4;
    if (s.order_type != 1) return;
    s.no_order_deltas = r.flag();
    s.offset_other = r.se();
    s.offset_bottom = r.se();
    const uint32_t count = r.ue_to(255);
    for (uint32_t i = 0; i < count && r.ok(); ++i) s.cycle.push_back(r.se());
}

void read_size(BitReader& r, StreamInfo& info, bool& frames_only, uint32_t crop_x, uint32_t crop_y) {
    const uint32_t across = r.ue_to(kMostOfASide - 1) + 1;
    uint32_t down = r.ue_to(kMostOfASide - 1) + 1;
    frames_only = r.flag();
    if (!frames_only) {                                 // the height was that of a field, or of pairs of macroblocks
        r.flag();                                       // mb_adaptive_frame_field_flag
        down *= 2;
        crop_y *= 2;
    }
    r.flag();                                           // direct_8x8_inference_flag
    if (down > kMostOfASide || across * down > kMostMacroblocks) return r.fail();
    info.interlaced = !frames_only;
    info.width = across * 16;
    info.height = down * 16;

    uint64_t left = 0, right = 0, top = 0, bottom = 0;
    if (r.flag()) {
        left = uint64_t(r.ue()) * crop_x;
        right = uint64_t(r.ue()) * crop_x;
        top = uint64_t(r.ue()) * crop_y;
        bottom = uint64_t(r.ue()) * crop_y;
    }
    if (left + right >= info.width || top + bottom >= info.height) return r.fail();
    info.crop_left = uint32_t(left);
    info.crop_top = uint32_t(top);
    info.crop_width = info.width - uint32_t(left + right);
    info.crop_height = info.height - uint32_t(top + bottom);
}
}  // namespace

bool read_sps(std::span<const uint8_t> body, Sps& out) {
    BitReader r(body, Escapes::H264);
    Sps s;
    s.info.profile = r.bits(8);
    const uint32_t constraints = r.bits(8);
    s.info.level = r.bits(8);
    s.id = r.ue_to(31);

    uint32_t chroma = 1;                                // chroma_format_idc: 0 none, 1 4:2:0, 2 4:2:2, 3 4:4:4
    if (says_chroma_format(s.info.profile)) {
        chroma = r.ue_to(3);
        if (chroma == 3) s.planes_apart = r.flag();
        r.ue_to(6);                                     // bits of luma and chroma, over 8
        r.ue_to(6);
        r.flag();                                       // qpprime_y_zero_transform_bypass_flag
        if (r.flag())
            for (uint32_t i = 0; i < (chroma == 3 ? 12u : 8u); ++i)
                if (r.flag()) skip_scaling_list(r, i < 6 ? 16 : 64);
    }
    s.colour_weights = chroma != 0 && !s.planes_apart;

    read_order(r, s);
    s.info.reference_frames = r.ue_to(16);
    r.flag();                                           // gaps_in_frame_num_value_allowed_flag
    // The crop counts in samples of chroma.
    read_size(r, s.info, s.frames_only, s.colour_weights && chroma < 3 ? 2 : 1, s.colour_weights && chroma < 2 ? 2 : 1);

    std::optional<uint32_t> reorder;
    if (r.flag()) read_vui(r, s.info, reorder);
    if (!r.flag()) r.fail();                            // the bit that ends every unit: without it the end is missing
    if (!r.ok()) return false;

    if (s.order_type == 2 || only_intra(s.info.profile, constraints)) s.info.reorder_frames = 0;       // shown as they are decoded
    else s.info.reorder_frames = reorder ? *reorder : std::max(frames_in_buffer(s.info, constraints), s.info.reference_frames);
    out = std::move(s);
    return true;
}

}  // namespace nue::legacy::host_video::h264
