// Streams written bit by bit: the tests make their own films, or at least the headers of them.
#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

using Bytes = std::vector<uint8_t>;

class Bits {
public:
    Bits& u(uint32_t count, uint64_t value) {
        for (uint32_t i = count; i-- > 0;) {
            if (used_ == 0) bytes_.push_back(0);
            bytes_.back() = uint8_t(bytes_.back() | (value >> i & 1) << (7 - used_));
            used_ = (used_ + 1) % 8;
        }
        return *this;
    }
    Bits& flag(bool value) { return u(1, value); }
    Bits& ue(uint32_t value) {                          // 9.1: as many zeros as there are digits after the first
        const uint64_t code = uint64_t(value) + 1;
        const uint32_t digits = uint32_t(std::bit_width(code));
        return u(digits - 1, 0).u(digits, code);
    }
    Bits& se(int32_t value) { return ue(value > 0 ? uint32_t(value) * 2 - 1 : uint32_t(-int64_t(value)) * 2); }
    Bits& stop() {                                      // rbsp_trailing_bits
        u(1, 1);
        used_ = 0;
        return *this;
    }
    Bits& bytes(std::initializer_list<uint8_t> more) {
        for (uint8_t b : more) u(8, b);
        return *this;
    }
    const Bytes& written() const { return bytes_; }

private:
    Bytes bytes_;
    uint32_t used_ = 0;                                 // bits of the last byte
};

inline Bytes section(uint8_t code, const Bytes& body) {        // of an MPEG
    Bytes out = {0, 0, 1, code};
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

inline Bytes nal(uint8_t header, const Bytes& body) {  // of H.264, with the bytes that keep start codes out
    Bytes out = {0, 0, 0, 1, header};
    uint32_t zeros = 0;
    for (uint8_t b : body) {
        if (zeros >= 2 && b <= 3) {
            out.push_back(3);
            zeros = 0;
        }
        out.push_back(b);
        zeros = b == 0 ? zeros + 1 : 0;
    }
    return out;
}

inline Bytes operator+(Bytes a, const Bytes& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

struct Random {                                         // the same everywhere
    uint64_t state = 0x9E3779B97F4A7C15;
    uint32_t operator()(uint32_t below) {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return uint32_t((state >> 32) % below);
    }
};
