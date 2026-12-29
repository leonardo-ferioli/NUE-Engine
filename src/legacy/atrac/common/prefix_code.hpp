// The prefix codes of both codecs. All are canonical: codewords count upwards from zero, the shorter ones first, so that a code is told by how many codewords there are of each
// length (1 to 12 bits) and by its symbols in the order of the codewords.
#pragma once
#include "bit_reader.hpp"
#include <array>
#include <cstdint>

namespace nue::legacy::atrac {

class PrefixCode {
public:
    static constexpr uint32_t kLongest = 12;

    PrefixCode() = default;
    PrefixCode(const uint8_t* counts, const uint8_t* symbols);      // both stay where they are; `symbols` has size() entries

    uint32_t read(BitReader& in) const {
        const uint32_t window = in.peek(kLongest);
        uint32_t length = shortest_;
        while (window >= end_[length]) ++length;                    // end_[kLongest] is above every window
        in.skip(length);
        return symbols_[(window >> (kLongest - length)) + offset_[length]];
    }
    uint32_t size() const { return size_; }                         // how many symbols it has
    bool complete() const { return complete_; }                     // every sequence of bits is a sequence of codewords

private:
    const uint8_t* symbols_ = nullptr;
    std::array<uint32_t, kLongest + 1> end_{};                      // for each length: the first window (12 bits) that belongs to a longer codeword
    std::array<uint32_t, kLongest + 1> offset_{};                   // codeword -> place of its symbol, modulo 2^32
    uint32_t shortest_ = kLongest, size_ = 0;
    bool complete_ = false;
};

}  // namespace nue::legacy::atrac
