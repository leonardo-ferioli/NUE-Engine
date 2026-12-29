// Whose frames the chip keeps, and the checksum of Ethernet, which the choice among groups uses as well.
#pragma once
#include <cstdint>
#include <span>

namespace nue::legacy::gamecube::bba {

// CRC-32 as it is sent: least significant bit of each byte first.
uint32_t crc32(std::span<const uint8_t> bytes, uint32_t crc = 0);

// `destination`: the first six bytes of a frame. `control`: NCRB. `address` has six bytes, `groups` eight: one bit for each value of the upper six bits of the CRC.
bool accepts(const uint8_t* destination, uint8_t control, const uint8_t* address, const uint8_t* groups);

}  // namespace nue::legacy::gamecube::bba
