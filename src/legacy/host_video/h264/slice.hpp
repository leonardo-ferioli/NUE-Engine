// The header of a slice (7.3.3): what kind of picture it belongs to and which place that picture has among the others.
#pragma once
#include "h264/nal.hpp"
#include "h264/parameter_sets.hpp"

namespace nue::legacy::host_video::h264 {

struct Slice {
    UnitType type = UnitType::Unknown;                  // SP counts as P, SI as I
    bool idr = false;                                   // the film begins anew here: nothing after it is shown before it
    bool reference = false;

    // The rest is only known when the parameter sets have come and the header is whole that far.
    bool known = false;
    std::shared_ptr<const Sps> sps;
    uint32_t frame_number = 0;                          // frame_num
    bool field = false, bottom = false;
    uint32_t order_low = 0;                             // pic_order_cnt_lsb
    int32_t order_delta_bottom = 0;                     // delta_pic_order_cnt_bottom
    int32_t order_delta[2] = {0, 0};                    // delta_pic_order_cnt
    bool spare = false;                                 // of a redundant copy of the picture
    bool forgets = false;                               // memory_management_control_operation 5: like an IDR picture, afterwards
};

UnitType slice_type(const Nal& nal);                    // Unknown: damaged
bool read_slice(const Nal& nal, const Sets& sets, Slice& out);       // false: not even the type can be read

}  // namespace nue::legacy::host_video::h264
