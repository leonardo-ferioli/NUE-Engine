// Numbers in the network's byte order, and the checksum of IP, ICMP, UDP and TCP.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::gamecube::usernet {

using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;

inline uint16_t get16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
inline uint32_t get32(const uint8_t* p) { return uint32_t(get16(p)) << 16 | get16(p + 2); }
inline void set16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v); }
inline void set32(uint8_t* p, uint32_t v) { set16(p, v >> 16); set16(p + 2, v & 0xFFFF); }
inline void put8(Bytes& to, uint32_t v) { to.push_back(uint8_t(v)); }
inline void put16(Bytes& to, uint32_t v) { put8(to, v >> 8); put8(to, v); }
inline void put32(Bytes& to, uint32_t v) { put16(to, v >> 16); put16(to, v & 0xFFFF); }
inline void put(Bytes& to, View bytes) { to.insert(to.end(), bytes.begin(), bytes.end()); }

// The sum of 16-bit words, not yet folded; every part but the last has an even number of bytes.
inline uint32_t sum(View bytes, uint32_t before = 0) {
    uint64_t s = before;
    for (size_t i = 0; i + 1 < bytes.size(); i += 2) s += get16(&bytes[i]);
    if (bytes.size() & 1) s += uint32_t(bytes.back()) << 8;
    while (s >> 32) s = (s & 0xFFFFFFFF) + (s >> 32);
    return uint32_t(s);
}
inline uint16_t checksum(uint32_t s) {                       // over something that contains its own right checksum: 0
    while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
    return uint16_t(~s);
}
// What UDP and TCP sum before themselves: both addresses, the protocol, the length.
inline uint32_t pseudo(uint32_t from, uint32_t to, uint8_t protocol, size_t length) {
    return (from >> 16) + (from & 0xFFFF) + (to >> 16) + (to & 0xFFFF) + protocol + uint32_t(length);
}

}  // namespace nue::legacy::gamecube::usernet
