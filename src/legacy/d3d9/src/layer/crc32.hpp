// CRC-32 (IEEE 802.3, zlib's: reflected polynomial 0xEDB88320, initial and final value 0xFFFFFFFF; "123456789" -> 0xCBF43926), the key of a texture
// level's content for LayerOptions::ready_texture_hook. arm64 with the CRC extension uses its instructions (crc32x: this polynomial, not crc32cx);
// elsewhere eight bytes a step from tables.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif

namespace nue::d3d9 {

namespace crc32_detail {
inline const std::array<std::array<uint32_t, 256>, 8>& tables() {
    static const std::array<std::array<uint32_t, 256>, 8> t = [] {
        std::array<std::array<uint32_t, 256>, 8> r{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            r[0][i] = c;
        }
        for (uint32_t i = 0; i < 256; ++i) for (int s = 1; s < 8; ++s) r[s][i] = (r[s - 1][i] >> 8) ^ r[0][r[s - 1][i] & 0xFF];
        return r;
    }();
    return t;
}
}  // namespace crc32_detail

inline uint32_t crc32_ieee(const void* data, size_t size) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint32_t c = 0xFFFFFFFFu;
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
    for (; size >= 8; size -= 8, p += 8) { uint64_t v; std::memcpy(&v, p, 8); c = __crc32d(c, v); }
    for (; size; --size, ++p) c = __crc32b(c, *p);
#else
    const auto& t = crc32_detail::tables();
    for (; size >= 8; size -= 8, p += 8) {
        uint32_t lo, hi;
        std::memcpy(&lo, p, 4); std::memcpy(&hi, p + 4, 4);   // little-endian hosts (every target of the layer)
        lo ^= c;
        c = t[7][lo & 0xFF] ^ t[6][(lo >> 8) & 0xFF] ^ t[5][(lo >> 16) & 0xFF] ^ t[4][lo >> 24] ^ t[3][hi & 0xFF] ^ t[2][(hi >> 8) & 0xFF] ^ t[1][(hi >> 16) & 0xFF] ^ t[0][hi >> 24];
    }
    for (; size; --size, ++p) c = (c >> 8) ^ t[0][(c ^ *p) & 0xFF];
#endif
    return c ^ 0xFFFFFFFFu;
}

}  // namespace nue::d3d9
