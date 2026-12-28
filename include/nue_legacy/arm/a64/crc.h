// crc32b to crc32x and crc32cb to crc32cx for recompiled 64-bit code: the plain division step, without the inversions before and after that a file's checksum has.
#pragma once
#include <cstdint>

namespace nue::legacy::arm {

namespace a64_crc {
// entry[k][b]: what the byte b leaves behind after k more bytes of zeros. The polynomial with its bits turned round.
template <uint32_t Polynomial> struct Tables {
    uint32_t entry[8][256] = {};
    constexpr Tables() {
        for (uint32_t b = 0; b < 256; ++b) {
            uint32_t v = b;
            for (int bit = 0; bit < 8; ++bit) v = v >> 1 ^ (v & 1 ? Polynomial : 0);
            entry[0][b] = v;
        }
        for (uint32_t k = 1; k < 8; ++k) for (uint32_t b = 0; b < 256; ++b) entry[k][b] = entry[k - 1][b] >> 8 ^ entry[0][entry[k - 1][b] & 0xFF];
    }
};
template <uint32_t Polynomial> inline constexpr Tables<Polynomial> kTables{};

template <uint32_t Polynomial, class T> inline uint32_t step(uint32_t crc, T value) {
    constexpr uint32_t n = sizeof(T);
    const uint64_t v = uint64_t(value) ^ crc;                           // the checksum lies over the first four bytes, or over as many as there are
    uint32_t out = n < 4 ? uint32_t(uint64_t(crc) >> (8 * n)) : 0;
    for (uint32_t i = 0; i < n; ++i) out ^= kTables<Polynomial>.entry[n - 1 - i][v >> (8 * i) & 0xFF];
    return out;
}
}  // namespace a64_crc

// T: uint8_t, uint16_t, uint32_t, uint64_t.
template <class T> inline uint32_t a64_crc32(uint32_t crc, T value) { return a64_crc::step<0xEDB88320u>(crc, value); }          // of zip and Ethernet
template <class T> inline uint32_t a64_crc32c(uint32_t crc, T value) { return a64_crc::step<0x82F63B78u>(crc, value); }         // Castagnoli's

}  // namespace nue::legacy::arm
