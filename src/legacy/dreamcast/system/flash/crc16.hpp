// The check value of a block of the flash memory (start 0xFFFF) and of the Q channel of a disc (start 0): polynomial 0x1021, highest bit first, inverted at the end.
#pragma once

#include <cstdint>

namespace nue::legacy::dreamcast::system {

inline uint16_t crc16(const uint8_t* bytes, uint32_t count, uint16_t start) {
    unsigned value = start;
    for (uint32_t i = 0; i < count; ++i) {
        value ^= unsigned(bytes[i]) << 8;
        for (unsigned bit = 0; bit < 8; ++bit) value = ((value << 1) ^ (value & 0x8000 ? 0x1021u : 0u)) & 0xFFFF;
    }
    return uint16_t(~value);
}

}  // namespace nue::legacy::dreamcast::system
