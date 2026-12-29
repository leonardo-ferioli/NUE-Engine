// Subchannel Q: 12 bytes that a disc has beside each sector. They say which track it is and what time, in the track and on the disc, and end with a checksum. The ones made here are what a disc has in nearly all of its sectors.
// Files beside an image have what is different: .sub every byte, .sbi only the sectors whose Q is wrong on purpose.
#pragma once

#include "image/source.hpp"
#include "nue_legacy/disc/disc.hpp"

#include <array>
#include <memory>
#include <string>
#include <unordered_map>

namespace nue::legacy::disc {

inline constexpr uint8_t kLeadOut = 0xAA;                          // the number of the track that follows the last one
inline constexpr uint32_t kSubcodeBytes = 96;                      // of a sector: 12 for each of the channels P to W

uint16_t q_checksum(const uint8_t q[12]);                          // of its first ten bytes, as the last two should be (high byte first)
// `control`: 4 data, 1 emphasis, 2 copying permitted, 8 four channels. `in_track`: sectors since the track began; in a pause (index 0) those that are left, 0 in the last one.
void make_q(uint8_t control, uint8_t track, uint8_t index, uint32_t in_track, uint32_t sector, uint8_t out[12]);

class Subchannel {
public:
    // Looks for <image>.sbi and <image>.sub. What is there and of no use is left out with a line in the log. True when one was taken.
    bool look_beside(const std::string& image, uint32_t read_ahead);
    // The 96 bytes of each sector are in `source`: those of the first at `offset`, `stride` bytes from one to the next. Not taken when no sector near the beginning has a Q with a right checksum, in either of the two orders.
    bool use(std::shared_ptr<Source> source, uint64_t offset, uint32_t stride);
    // `q` was made from the tracks; it becomes what the files say, when they do. `stored`: how many sectors the image keeps before this one, or -1 when it does not keep it.
    void apply(uint32_t sector, int64_t stored, uint8_t q[12]);
private:
    struct Difference { uint8_t from = 0, bytes = 0; std::array<uint8_t, 10> value{}; };
    bool read_sbi(const std::vector<uint8_t>& file);
    bool read_subcode(uint64_t sector, bool interleaved, uint8_t q[12]);

    std::unordered_map<uint32_t, Difference> differences_;
    std::shared_ptr<Source> source_;
    uint64_t offset_ = 0;
    uint32_t stride_ = kSubcodeBytes;
    bool interleaved_ = false;                                     // bit 6 of each byte is Q, rather than 12 bytes of it in a row
};

}  // namespace nue::legacy::disc
