#include "h264/slice.hpp"

namespace nue::legacy::host_video::h264 {
namespace {
// As slice_type has them, which goes from 0 to 9: five more say that all slices of the picture are alike.
enum Kind : uint32_t { P, B, I, SP, SI };

constexpr UnitType kTypes[5] = {UnitType::P, UnitType::B, UnitType::I, UnitType::P, UnitType::I};

void skip_list_changes(BitReader& r) {                  // ref_pic_list_modification, one list
    if (!r.flag()) return;
    while (r.ue_to(3) != 3 && r.ok()) r.ue();
}

void skip_weights(BitReader& r, uint32_t references, bool chroma) {
    for (uint32_t i = 0; i < references && r.ok(); ++i) {
        if (r.flag()) {
            r.se();
            r.se();
        }
        if (chroma && r.flag())
            for (int j = 0; j < 4; ++j) r.se();
    }
}

bool forgets_all(BitReader& r) {                        // dec_ref_pic_marking of a picture that is not IDR
    if (!r.flag()) return false;
    bool all = false;
    while (const uint32_t operation = r.ue_to(6)) {
        if (operation == 5) all = true;
        else r.ue();
        if (operation == 3) r.ue();
    }
    return all && r.ok();
}

// From the end of what says the picture's place to the marking of references.
bool read_marking(BitReader& r, const Pps& pps, uint32_t kind, bool chroma) {
    uint32_t references[2] = {pps.references[0], pps.references[1]};
    if (kind == B) r.flag();                            // direct_spatial_mv_pred_flag
    if (kind == P || kind == SP || kind == B) {
        if (r.flag()) {
            references[0] = r.ue_to(31) + 1;
            if (kind == B) references[1] = r.ue_to(31) + 1;
        }
        skip_list_changes(r);
        if (kind == B) skip_list_changes(r);
        if (kind == B ? pps.weighted_b == 1 : pps.weighted) {
            r.ue();                                     // luma_log2_weight_denom, chroma_log2_weight_denom
            if (chroma) r.ue();
            skip_weights(r, references[0], chroma);
            if (kind == B) skip_weights(r, references[1], chroma);
        }
    }
    return forgets_all(r);
}
}  // namespace

UnitType slice_type(const Nal& nal) {
    BitReader r(nal.body, Escapes::H264);
    r.ue();                                             // first_mb_in_slice
    const uint32_t type = r.ue_to(9);
    return r.ok() ? kTypes[type % 5] : UnitType::Unknown;
}

bool read_slice(const Nal& nal, const Sets& sets, Slice& out) {
    out = Slice();
    out.idr = nal.type == SliceIdr;
    out.reference = nal.reference;

    BitReader r(nal.body, Escapes::H264);
    r.ue();
    const uint32_t kind = r.ue_to(9) % 5;
    if (!r.ok()) return false;
    out.type = kTypes[kind];

    const auto pps = sets.pps.find(r.ue_to(255));
    if (!r.ok() || pps == sets.pps.end()) return true;
    const auto sps = sets.sps.find(pps->second.sps);
    if (sps == sets.sps.end()) return true;
    const Sps& s = *sps->second;

    if (s.planes_apart) r.skip(2);
    out.frame_number = r.bits(s.frame_number_bits);
    if (!s.frames_only) {
        out.field = r.flag();
        if (out.field) out.bottom = r.flag();
    }
    if (out.idr) r.ue();                                // idr_pic_id
    const bool order_of_bottom = pps->second.order_of_bottom && !out.field;
    if (s.order_type == 0) {
        out.order_low = r.bits(s.order_bits);
        if (order_of_bottom) out.order_delta_bottom = r.se();
    } else if (s.order_type == 1 && !s.no_order_deltas) {
        out.order_delta[0] = r.se();
        if (order_of_bottom) out.order_delta[1] = r.se();
    }
    if (pps->second.redundant) out.spare = r.ue() != 0;
    if (!r.ok()) return true;
    out.known = true;
    out.sps = sps->second;
    if (out.reference && !out.idr) out.forgets = read_marking(r, pps->second, kind, s.colour_weights);
    return true;
}

}  // namespace nue::legacy::host_video::h264
