// Subchannel Q: 12 bytes for each sector that say where on the disc it is. Made from the tracks, or read from a file beside the image: .sbi, the sectors in which a disc is not as its tracks say, or .sub, all of them.
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>

namespace nue::legacy::chd {

// The last two bytes: x^16 + x^12 + x^5 + 1 over the ten before them, inverted.
uint16_t q_checksum(const uint8_t q[12]);
inline bool q_is_right(const uint8_t q[12]) { const uint16_t sum = q_checksum(q); return q[10] == uint8_t(sum >> 8) && q[11] == uint8_t(sum); }
// A position: control in the upper half of the first byte and 1 in the lower, track, index, time in the track, 0, time on the disc, checksum. Track 0xAA is what follows the last one.
void make_q(uint8_t control, uint8_t track, uint8_t index, uint32_t in_track, uint32_t sector, uint8_t out[12]);
// Channel Q of the 96 bytes of a sector as the disc has them, each with one bit of all eight.
void q_of_raw(const uint8_t raw[96], uint8_t out[12]);

class SubchannelFile {
public:
    // Looks for <image without its ending>.sbi, then .sub. None of them is an error; one that is not what it seems is told to the log and left out.
    void look_beside(const std::string& image_path);
    // `q` holds what the tracks say. Puts in what the files have for the sector; false when that is nothing.
    bool apply(uint32_t sector, uint8_t q[12]);
private:
    struct Close { void operator()(std::FILE* f) const { std::fclose(f); } };
    struct Difference { uint8_t kind = 0; std::array<uint8_t, 10> bytes{}; };
    bool read_sbi(std::FILE* file);

    std::unordered_map<uint32_t, Difference> differences_;
    std::unique_ptr<std::FILE, Close> sub_;
    uint32_t sub_sectors_ = 0;
};

}  // namespace nue::legacy::chd
