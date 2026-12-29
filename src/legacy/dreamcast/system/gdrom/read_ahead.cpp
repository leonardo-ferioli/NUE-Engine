#include "read_ahead.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::gdrom {

void ReadAhead::ask(uint32_t fad, uint32_t count, uint64_t start) {
    if (reading_ && fad >= next_ && fad - next_ <= kept_) {
        // Whatever time has passed, not more than the buffer is behind the last request.
        const uint64_t behind = uint64_t(next_ - first_) + kept_;  // sectors from first_ to where it has to stop
        if (start > zero_ + behind * sector_) {
            zero_ = start;
            first_ = next_ + kept_;                                // the buffer is full, and there it goes on now
            if (fad < first_) {                                    // all the same to `ready`: the sectors before it were there earlier
                const uint64_t before = uint64_t(first_ - fad) * sector_;
                zero_ = start > before ? start - before : 0;
                first_ = fad;
            }
        }
    } else {
        first_ = fad;
        zero_ = start + seek_;
        reading_ = true;
    }
    next_ = fad + count;
}

}  // namespace nue::legacy::dreamcast::system::gdrom
