// The bits of a video header, highest first. Reading past the end gives zeros, and ok() is false from then on: a header is read to its end and asked once.
#pragma once
#include <cstdint>
#include <span>

namespace nue::legacy::host_video {

enum class Escapes : uint8_t { None, H264 };            // H.264 writes a 3 after two zeros, so that no start code comes up inside a unit (7.4.1); it is left out here

class BitReader {
public:
    BitReader(std::span<const uint8_t> bytes, Escapes escapes) : bytes_(bytes), escapes_(escapes) {}

    uint32_t bits(uint32_t count);                      // 0 to 32
    bool flag() { return bits(1) != 0; }
    void skip(uint32_t count);                          // as many as wanted
    // Exponential Golomb codes (9.1), as far as 2^32 - 2.
    uint32_t ue();
    uint32_t ue_to(uint32_t most);                      // a value above it is damage
    int32_t se();

    void fail() { failed_ = true; }
    bool ok() const { return !failed_; }

private:
    bool load();                                        // the next byte; false: there is none

    std::span<const uint8_t> bytes_;
    size_t at_ = 0;
    uint32_t zeros_ = 0;                                // zero bytes in a row
    uint32_t left_ = 0;                                 // bits of current_ that are not read yet
    uint8_t current_ = 0;
    Escapes escapes_;
    bool failed_ = false;
};

}  // namespace nue::legacy::host_video
