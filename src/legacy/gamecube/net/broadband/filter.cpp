#include "broadband/filter.hpp"
#include "broadband/registers.hpp"

#include <algorithm>
#include <array>

namespace nue::legacy::gamecube::bba {
namespace {
constexpr std::array<uint32_t, 256> kTable = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int bit = 0; bit < 8; ++bit) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1;
        t[i] = c;
    }
    return t;
}();

// The chip computes the CRC with its most significant bit first and takes the upper six bits. Here they are the lower six, the other way round.
uint32_t group_bit(const uint8_t* address) {
    const uint32_t crc = ~crc32({address, 6});
    uint32_t n = 0;
    for (int bit = 0; bit < 6; ++bit) n = n << 1 | (crc >> bit & 1);
    return n;
}
}  // namespace

uint32_t crc32(std::span<const uint8_t> bytes, uint32_t crc) {
    crc = ~crc;
    for (const uint8_t b : bytes) crc = crc >> 8 ^ kTable[(crc ^ b) & 0xFF];
    return ~crc;
}

bool accepts(const uint8_t* destination, uint8_t control, const uint8_t* address, const uint8_t* groups) {
    if (control & kPr) return true;
    if (!(destination[0] & 1)) return std::equal(address, address + 6, destination);
    if (std::all_of(destination, destination + 6, [](uint8_t b) { return b == 0xFF; })) return control & kAb;
    if (control & kPm) return true;
    const uint32_t n = group_bit(destination);
    return groups[n / 8] >> (n % 8) & 1;
}

}  // namespace nue::legacy::gamecube::bba
