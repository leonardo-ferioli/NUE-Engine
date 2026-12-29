#include "h264/picture_order.hpp"

#include <algorithm>

namespace nue::legacy::host_video::h264 {

PictureOrder::Counts PictureOrder::from_low_bits(const Slice& slice) {          // 8.2.1.1
    if (slice.idr) high_ = low_ = 0;
    const int64_t range = int64_t(1) << slice.sps->order_bits, low = slice.order_low;
    int64_t high = high_;
    if (low < low_ && low_ - low >= range / 2) high += range;
    else if (low > low_ && low - low_ > range / 2) high -= range;
    if (slice.reference) {
        high_ = high;
        low_ = low;
    }
    return {high + low, high + low + slice.order_delta_bottom};
}

int64_t PictureOrder::frame_number(const Slice& slice) {
    if (slice.idr) offset_ = 0;
    else if (number_ > slice.frame_number) offset_ += int64_t(1) << slice.sps->frame_number_bits;
    number_ = slice.frame_number;
    return offset_ + number_;
}

PictureOrder::Counts PictureOrder::from_frame_numbers(const Slice& slice) {
    const Sps& s = *slice.sps;
    int64_t number = frame_number(slice);
    if (number > INT32_MAX) return {number, number};    // beyond what a count may be, and the products below stay in range
    if (s.order_type == 2) {                            // 8.2.1.3: shown as decoded
        const int64_t count = slice.idr ? 0 : 2 * number - (slice.reference ? 0 : 1);
        return {count, count};
    }

    const int64_t length = int64_t(s.cycle.size());     // 8.2.1.2: the distances between the frames repeat
    if (length == 0) number = 0;
    if (!slice.reference && number > 0) --number;
    int64_t count = 0;
    if (number > 0) {
        int64_t whole = 0;
        for (int64_t i = 0; i < length; ++i) {
            whole += s.cycle[size_t(i)];
            if (i <= (number - 1) % length) count += s.cycle[size_t(i)];
        }
        count += (number - 1) / length * whole;
    }
    if (!slice.reference) count += s.offset_other;
    if (slice.field) return {count + slice.order_delta[0], count + s.offset_bottom + slice.order_delta[0]};
    const int64_t top = count + slice.order_delta[0];
    return {top, top + s.offset_bottom + slice.order_delta[1]};
}

std::optional<int64_t> PictureOrder::next(const Slice& slice) {
    const Counts counts = slice.sps->order_type == 0 ? from_low_bits(slice) : from_frame_numbers(slice);
    int64_t shown = std::min(counts.top, counts.bottom);
    if (slice.field) shown = slice.bottom ? counts.bottom : counts.top;
    if (slice.forgets) {                                // what comes later counts from this picture, whose own count becomes 0
        high_ = 0;
        low_ = slice.bottom ? 0 : counts.top - shown;
        offset_ = 0;
        number_ = 0;
        return 0;
    }
    if (shown < INT32_MIN || shown > INT32_MAX) return std::nullopt;
    return shown;
}

}  // namespace nue::legacy::host_video::h264
