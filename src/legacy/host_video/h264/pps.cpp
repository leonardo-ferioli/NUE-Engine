#include "h264/parameter_sets.hpp"

#include <bit>

namespace nue::legacy::host_video::h264 {
namespace {
void skip_slice_groups(BitReader& r, uint32_t groups) {        // flexible macroblock ordering: only the Baseline and Extended profiles have it
    const uint32_t type = r.ue_to(6);
    if (type == 0) {
        for (uint32_t i = 0; i < groups && r.ok(); ++i) r.ue();
    } else if (type == 2) {
        for (uint32_t i = 0; i + 1 < groups && r.ok(); ++i) {
            r.ue();
            r.ue();
        }
    } else if (type >= 3 && type <= 5) {
        r.flag();
        r.ue();
    } else if (type == 6) {
        const uint64_t units = uint64_t(r.ue()) + 1;
        const uint32_t bits = uint32_t(std::bit_width(groups - 1));             // Ceil(Log2(groups))
        for (uint64_t i = 0; i < units && r.ok(); ++i) r.bits(bits);
    }
}
}  // namespace

bool read_pps(std::span<const uint8_t> body, Pps& out) {
    BitReader r(body, Escapes::H264);
    Pps p;
    p.id = r.ue_to(255);
    p.sps = r.ue_to(31);
    r.flag();                                           // entropy_coding_mode_flag
    p.order_of_bottom = r.flag();
    if (const uint32_t more = r.ue_to(7)) skip_slice_groups(r, more + 1);
    for (uint32_t& references : p.references) references = r.ue_to(31) + 1;
    p.weighted = r.flag();
    p.weighted_b = r.bits(2);
    if (p.weighted_b == 3) r.fail();
    r.se();                                             // pic_init_qp_minus26, pic_init_qs_minus26, chroma_qp_index_offset
    r.se();
    r.se();
    r.flag();                                           // deblocking_filter_control_present_flag
    r.flag();                                           // constrained_intra_pred_flag
    p.redundant = r.flag();
    if (!r.ok()) return false;                          // what may follow is about the 8x8 transform
    out = p;
    return true;
}

}  // namespace nue::legacy::host_video::h264
