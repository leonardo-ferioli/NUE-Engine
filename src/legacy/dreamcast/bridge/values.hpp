// Values of 1, 2 or 4 bytes in guest memory, as the bridge's slow paths move them.
#pragma once

#include "nue_legacy/machine/endian.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::bridge {

inline uint64_t get(const uint8_t* p, unsigned bytes) {
    return bytes == 1 ? *p : bytes == 2 ? machine::load_le<uint16_t>(p) : machine::load_le<uint32_t>(p);
}
inline void put(uint8_t* p, uint64_t value, unsigned bytes) {
    if (bytes == 1) *p = uint8_t(value);
    else if (bytes == 2) machine::store_le(p, uint16_t(value));
    else machine::store_le(p, uint32_t(value));
}

}  // namespace nue::legacy::dreamcast::bridge
