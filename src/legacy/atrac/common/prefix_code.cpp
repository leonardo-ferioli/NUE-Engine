#include "prefix_code.hpp"

namespace nue::legacy::atrac {

PrefixCode::PrefixCode(const uint8_t* counts, const uint8_t* symbols) : symbols_(symbols) {
    uint32_t word = 0;                                  // next codeword of the current length
    for (uint32_t length = 1; length <= kLongest; ++length) {
        const uint32_t count = counts[length - 1];
        word <<= 1;
        offset_[length] = size_ - word;
        word += count;
        size_ += count;
        end_[length] = word << (kLongest - length);
        if (count != 0 && shortest_ == kLongest) shortest_ = length;
    }
    complete_ = end_[kLongest] == 1u << kLongest;
    end_[kLongest] = 1u << kLongest;
}

}  // namespace nue::legacy::atrac
