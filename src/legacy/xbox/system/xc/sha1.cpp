#include "xc/sha1.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace nue::legacy::xbox::system::xc {
namespace {

uint32_t load(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void store(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v); }

void compress(uint32_t (&state)[5], const uint8_t* block) {
    uint32_t w[80];
    for (int n = 0; n < 16; ++n) w[n] = load(block + n * 4);
    for (int n = 16; n < 80; ++n) w[n] = std::rotl(w[n - 3] ^ w[n - 8] ^ w[n - 14] ^ w[n - 16], 1);
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
    for (int n = 0; n < 80; ++n) {
        const uint32_t f = n < 20 ? (b & c) | (~b & d) : n < 40 ? b ^ c ^ d : n < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
        const uint32_t constant = n < 20 ? 0x5A827999 : n < 40 ? 0x6ED9EBA1 : n < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
        const uint32_t next = std::rotl(a, 5) + f + e + constant + w[n];
        e = d;
        d = c;
        c = std::rotl(b, 30);
        b = a;
        a = next;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}
}  // namespace

void sha_init(ShaContext& c) {
    c = {};
    c.State[0] = 0x67452301;
    c.State[1] = 0xEFCDAB89;
    c.State[2] = 0x98BADCFE;
    c.State[3] = 0x10325476;
    c.State[4] = 0xC3D2E1F0;
}

void sha_update(ShaContext& c, const uint8_t* data, uint32_t bytes) {
    uint32_t held = c.Count[1] % kShaBlock;
    c.Count[1] += bytes;
    if (c.Count[1] < bytes) ++c.Count[0];
    while (bytes) {
        if (!held && bytes >= kShaBlock) {                  // whole blocks need no copy
            compress(c.State, data);
            data += kShaBlock;
            bytes -= kShaBlock;
            continue;
        }
        const uint32_t n = std::min(bytes, kShaBlock - held);
        std::memcpy(c.Buffer + held, data, n);
        data += n;
        bytes -= n;
        held += n;
        if (held < kShaBlock) return;
        compress(c.State, c.Buffer);
        held = 0;
    }
}

void sha_final(ShaContext& c, uint8_t* digest) {
    uint8_t end[kShaBlock + 8] = {0x80};
    const uint32_t held = c.Count[1] % kShaBlock, fill = held < 56 ? 56 - held : 120 - held;
    store(end + fill, c.Count[0] << 3 | c.Count[1] >> 29);  // the length in bits
    store(end + fill + 4, c.Count[1] << 3);
    sha_update(c, end, fill + 8);
    for (int n = 0; n < 5; ++n) store(digest + n * 4, c.State[n]);
    sha_init(c);
}

}  // namespace nue::legacy::xbox::system::xc
