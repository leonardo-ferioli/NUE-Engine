// The name of a function as PlayStation 4 images have it: 11 characters made from the SHA-1 of its real name (NID). NUE's tables hold the real names and work the NIDs
// out, so no list of names is needed. Header only, constexpr; the loader's images and the recompiler's reader have the same 11 characters.
//
// The 16 bytes appended to the name are a constant of the naming scheme, the same in every program; they decrypt nothing (docs/THIRD_PARTY_PS4.md).
#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace nue::legacy::ps4 {

struct Nid {
    char text[12] = {};                                // 11 characters and a zero
    constexpr operator std::string_view() const { return {text, 11}; }
    constexpr bool operator==(const Nid& o) const { return std::string_view(*this) == std::string_view(o); }
};

namespace detail {
constexpr uint32_t rotate(uint32_t v, int n) { return v << n | v >> (32 - n); }
constexpr void sha1_block(std::array<uint32_t, 5>& h, const std::array<uint8_t, 64>& b) {
    uint32_t w[80] = {};
    for (int i = 0; i < 16; ++i) w[i] = uint32_t(b[4 * i]) << 24 | uint32_t(b[4 * i + 1]) << 16 | uint32_t(b[4 * i + 2]) << 8 | b[4 * i + 3];
    for (int i = 16; i < 80; ++i) w[i] = rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], c1 = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
        const uint32_t f = i < 20 ? (c1 & c) | (~c1 & d) : i < 40 ? c1 ^ c ^ d : i < 60 ? (c1 & c) | (c1 & d) | (c & d) : c1 ^ c ^ d;
        const uint32_t k = i < 20 ? 0x5A827999u : i < 40 ? 0x6ED9EBA1u : i < 60 ? 0x8F1BBCDCu : 0xCA62C1D6u;
        const uint32_t t = rotate(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rotate(c1, 30); c1 = a; a = t;
    }
    h[0] += a; h[1] += c1; h[2] += c; h[3] += d; h[4] += e;
}
}  // namespace detail

constexpr Nid nid_of(std::string_view name) {
    constexpr uint8_t kSuffix[16] = {0x51, 0x8D, 0x64, 0xA6, 0x35, 0xDE, 0xD8, 0xC1, 0xE6, 0xB0, 0x39, 0xB1, 0xC3, 0xE5, 0x52, 0x30};
    constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";
    std::array<uint32_t, 5> h = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    std::array<uint8_t, 64> block = {};
    size_t used = 0;
    const uint64_t bits = (name.size() + 16) * 8;
    const auto put = [&](uint8_t v) { block[used++] = v; if (used == 64) { detail::sha1_block(h, block); block = {}; used = 0; } };
    for (const char ch : name) put(uint8_t(ch));
    for (const uint8_t v : kSuffix) put(v);
    put(0x80);
    while (used != 56) put(0);
    for (int i = 7; i >= 0; --i) put(uint8_t(bits >> (8 * i)));
    // the first eight bytes of the digest, read as a little-endian number
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= uint64_t(uint8_t(h[i / 4] >> (24 - 8 * (i % 4)))) << (8 * i);
    Nid nid;
    for (int i = 0; i < 10; ++i) nid.text[i] = kAlphabet[v >> (58 - 6 * i) & 63];
    nid.text[10] = kAlphabet[(v & 15) * 4];
    return nid;
}

}  // namespace nue::legacy::ps4
