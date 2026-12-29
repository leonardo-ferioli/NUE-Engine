#include "bits/bit_reader.hpp"

#include <algorithm>

namespace nue::legacy::host_video {

bool BitReader::load() {
    if (escapes_ == Escapes::H264 && zeros_ >= 2 && at_ < bytes_.size() && bytes_[at_] == 3) {
        ++at_;
        zeros_ = 0;
    }
    if (at_ >= bytes_.size()) return false;
    current_ = bytes_[at_++];
    zeros_ = current_ == 0 ? zeros_ + 1 : 0;
    left_ = 8;
    return true;
}

uint32_t BitReader::bits(uint32_t count) {
    uint32_t value = 0;
    while (count != 0 && !failed_) {
        if (left_ == 0 && !load()) {
            failed_ = true;
            break;
        }
        const uint32_t take = std::min(count, left_);
        left_ -= take;
        count -= take;
        value = value << take | (uint32_t(current_) >> left_ & ((1u << take) - 1));
    }
    return failed_ ? 0 : value;
}

void BitReader::skip(uint32_t count) {
    while (count != 0 && !failed_) {
        const uint32_t take = std::min(count, 32u);
        bits(take);
        count -= take;
    }
}

uint32_t BitReader::ue() {
    uint32_t zeros = 0;
    while (!flag()) {
        if (failed_ || ++zeros > 31) {
            failed_ = true;
            return 0;
        }
    }
    return (1u << zeros) - 1 + bits(zeros);
}

uint32_t BitReader::ue_to(uint32_t most) {
    const uint32_t value = ue();
    if (value <= most) return value;
    failed_ = true;
    return 0;
}

int32_t BitReader::se() {
    const uint32_t code = ue();                         // 0, 1, -1, 2, -2...
    const int32_t half = int32_t(code >> 1);
    return (code & 1) ? half + 1 : -half;
}

}  // namespace nue::legacy::host_video
