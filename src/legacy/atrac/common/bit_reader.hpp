// The bits of a frame, highest bit of each byte first. Reading past the end gives zeros and is remembered: the parsers ask once, when they are done.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace nue::legacy::atrac {

class BitReader {
public:
    BitReader() = default;
    explicit BitReader(std::span<const uint8_t> data) : data_(data) {}

    uint32_t peek(uint32_t count) const {               // up to 24 bits
        if (count == 0) return 0;
        const size_t byte = at_ / 8;
        uint32_t word = 0;
        for (size_t i = 0; i < 4; ++i) word = (word << 8) | (byte + i < data_.size() ? data_[byte + i] : 0u);
        return (word << (at_ % 8)) >> (32 - count);
    }
    void skip(uint32_t count) { at_ += count; }
    uint32_t take(uint32_t count) {
        const uint32_t value = peek(count);
        at_ += count;
        return value;
    }
    bool flag() { return take(1) != 0; }

    size_t left() const { return at_ < data_.size() * 8 ? data_.size() * 8 - at_ : 0; }
    bool overrun() const { return at_ > data_.size() * 8; }

private:
    std::span<const uint8_t> data_;
    size_t at_ = 0;
};

// A number of `bits` bits in two's complement.
inline int32_t signed_bits(uint32_t value, uint32_t bits) {
    const uint32_t sign = 1u << (bits - 1);
    return static_cast<int32_t>((value & (2 * sign - 1)) ^ sign) - static_cast<int32_t>(sign);
}

}  // namespace nue::legacy::atrac
