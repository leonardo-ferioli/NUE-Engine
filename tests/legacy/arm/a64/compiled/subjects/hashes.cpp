// Checksums and ciphers. For the guest with the instructions that the processor has for them, for this machine as the standards describe them; the known answers are said too.
#include "subject.hpp"
#if defined(SUBJECT_GUEST)
#include <arm_acle.h>
#include <arm_neon.h>
#endif

namespace {

[[maybe_unused]] uint32_t turn_left(uint32_t v, uint32_t n) { return v << n | v >> (32 - n); }
[[maybe_unused]] uint32_t turn_right(uint32_t v, uint32_t n) { return v >> n | v << (32 - n); }
[[maybe_unused]] uint32_t from_big(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

constexpr uint32_t kRounds[64] = {
    0x428A2F98, 0x71374491, 0xB5C0FBCF, 0xE9B5DBA5, 0x3956C25B, 0x59F111F1, 0x923F82A4, 0xAB1C5ED5, 0xD807AA98, 0x12835B01, 0x243185BE, 0x550C7DC3, 0x72BE5D74, 0x80DEB1FE, 0x9BDC06A7, 0xC19BF174,
    0xE49B69C1, 0xEFBE4786, 0x0FC19DC6, 0x240CA1CC, 0x2DE92C6F, 0x4A7484AA, 0x5CB0A9DC, 0x76F988DA, 0x983E5152, 0xA831C66D, 0xB00327C8, 0xBF597FC7, 0xC6E00BF3, 0xD5A79147, 0x06CA6351, 0x14292967,
    0x27B70A85, 0x2E1B2138, 0x4D2C6DFC, 0x53380D13, 0x650A7354, 0x766A0ABB, 0x81C2C92E, 0x92722C85, 0xA2BFE8A1, 0xA81A664B, 0xC24B8B70, 0xC76C51A3, 0xD192E819, 0xD6990624, 0xF40E3585, 0x106AA070,
    0x19A4C116, 0x1E376C08, 0x2748774C, 0x34B0BCB5, 0x391C0CB3, 0x4ED8AA4A, 0x5B9CCA4F, 0x682E6FF3, 0x748F82EE, 0x78A5636F, 0x84C87814, 0x8CC70208, 0x90BEFFFA, 0xA4506CEB, 0xBEF9A3F7, 0xC67178F2};
constexpr uint32_t kOldRounds[4] = {0x5A827999, 0x6ED9EBA1, 0x8F1BBCDC, 0xCA62C1D6};

// ---- one block of each, with the instructions
#if defined(SUBJECT_GUEST)
NOINLINE uint32_t crc(uint32_t c, const uint8_t* p, uint32_t n) {
    for (; n >= 8; n -= 8, p += 8) { uint64_t v; __builtin_memcpy(&v, p, 8); c = __crc32d(c, v); }
    if (n & 4) { uint32_t v; __builtin_memcpy(&v, p, 4); c = __crc32w(c, v); p += 4; }
    if (n & 2) { uint16_t v; __builtin_memcpy(&v, p, 2); c = __crc32h(c, v); p += 2; }
    return n & 1 ? __crc32b(c, *p) : c;
}
NOINLINE uint32_t crc_c(uint32_t c, const uint8_t* p, uint32_t n) {
    for (; n >= 8; n -= 8, p += 8) { uint64_t v; __builtin_memcpy(&v, p, 8); c = __crc32cd(c, v); }
    if (n & 4) { uint32_t v; __builtin_memcpy(&v, p, 4); c = __crc32cw(c, v); p += 4; }
    if (n & 2) { uint16_t v; __builtin_memcpy(&v, p, 2); c = __crc32ch(c, v); p += 2; }
    return n & 1 ? __crc32cb(c, *p) : c;
}
NOINLINE void sha1(uint32_t* state, const uint8_t* p) {
    uint32x4_t abcd = vld1q_u32(state), w[4];
    for (int n = 0; n < 4; ++n) w[n] = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(p + 16 * n)));
    uint32_t e = state[4];
    for (int n = 0; n < 20; ++n) {
        const uint32x4_t k = vaddq_u32(w[n & 3], vdupq_n_u32(kOldRounds[n / 5]));
        const uint32_t next = vsha1h_u32(vgetq_lane_u32(abcd, 0));
        abcd = n < 5 ? vsha1cq_u32(abcd, e, k) : n >= 10 && n < 15 ? vsha1mq_u32(abcd, e, k) : vsha1pq_u32(abcd, e, k);
        e = next;
        w[n & 3] = vsha1su1q_u32(vsha1su0q_u32(w[n & 3], w[(n + 1) & 3], w[(n + 2) & 3]), w[(n + 3) & 3]);
    }
    vst1q_u32(state, vaddq_u32(vld1q_u32(state), abcd));
    state[4] += e;
}
NOINLINE void sha256(uint32_t* state, const uint8_t* p) {
    uint32x4_t a = vld1q_u32(state), e = vld1q_u32(state + 4), w[4];
    for (int n = 0; n < 4; ++n) w[n] = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(p + 16 * n)));
    for (int n = 0; n < 16; ++n) {
        const uint32x4_t k = vaddq_u32(w[n & 3], vld1q_u32(kRounds + 4 * n)), before = a;
        a = vsha256hq_u32(a, e, k);
        e = vsha256h2q_u32(e, before, k);
        w[n & 3] = vsha256su1q_u32(vsha256su0q_u32(w[n & 3], w[(n + 1) & 3]), w[(n + 2) & 3], w[(n + 3) & 3]);
    }
    vst1q_u32(state, vaddq_u32(vld1q_u32(state), a));
    vst1q_u32(state + 4, vaddq_u32(vld1q_u32(state + 4), e));
}
NOINLINE void encrypt(const uint8_t (&keys)[11][16], const uint8_t* from, uint8_t* to) {
    uint8x16_t v = vld1q_u8(from);
    for (int n = 0; n < 9; ++n) v = vaesmcq_u8(vaeseq_u8(v, vld1q_u8(keys[n])));
    vst1q_u8(to, veorq_u8(vaeseq_u8(v, vld1q_u8(keys[9])), vld1q_u8(keys[10])));
}
NOINLINE void decrypt(const uint8_t (&keys)[11][16], const uint8_t* from, uint8_t* to) {
    uint8x16_t v = veorq_u8(vld1q_u8(from), vld1q_u8(keys[10]));                        // the inverse step by step: no other keys are needed
    for (int n = 9; n > 0; --n) v = vaesimcq_u8(veorq_u8(vaesdq_u8(v, vdupq_n_u8(0)), vld1q_u8(keys[n])));
    vst1q_u8(to, veorq_u8(vaesdq_u8(v, vdupq_n_u8(0)), vld1q_u8(keys[0])));
}
NOINLINE void without_carries(uint64_t a, uint64_t b, uint64_t* to) { vst1q_u64(to, vreinterpretq_u64_p128(vmull_p64(poly64_t(a), poly64_t(b)))); }
#endif

// ---- and as the standards have them
uint8_t twice(uint8_t v) { return uint8_t(v << 1 ^ (v & 0x80 ? 0x1B : 0)); }
uint8_t times(uint8_t a, uint8_t b) { uint8_t r = 0; for (; b; b >>= 1, a = twice(a)) if (b & 1) r ^= a; return r; }
struct Boxes {
    uint8_t there[256], back[256];
    Boxes() {
        for (uint32_t v = 0; v < 256; ++v) {
            uint8_t inverse = 0;
            for (uint32_t w = 1; v && w < 256 && !inverse; ++w) if (times(uint8_t(v), uint8_t(w)) == 1) inverse = uint8_t(w);
            uint8_t r = 0x63;
            for (uint32_t n = 0; n < 5; ++n) r ^= uint8_t(inverse << n | inverse >> (8 - n));
            there[v] = r;
            back[r] = uint8_t(v);
        }
    }
};
const Boxes& boxes() { static const Boxes b; return b; }
void expand(const uint8_t* key, uint8_t (&keys)[11][16]) {
    uint8_t* const k = keys[0];
    __builtin_memcpy(k, key, 16);
    uint8_t round = 1;
    for (int n = 16; n < 176; n += 4) {
        uint8_t t[4] = {k[n - 4], k[n - 3], k[n - 2], k[n - 1]};
        if (n % 16 == 0) {
            const uint8_t first = t[0];
            t[0] = uint8_t(boxes().there[t[1]] ^ round), t[1] = boxes().there[t[2]], t[2] = boxes().there[t[3]], t[3] = boxes().there[first];
            round = twice(round);
        }
        for (int i = 0; i < 4; ++i) k[n + i] = k[n + i - 16] ^ t[i];
    }
}
#if !defined(SUBJECT_GUEST)
uint32_t checksum(uint32_t c, const uint8_t* p, uint32_t n, uint32_t polynomial) {
    for (; n--; ++p) { c ^= *p; for (int bit = 0; bit < 8; ++bit) c = c >> 1 ^ (c & 1 ? polynomial : 0); }
    return c;
}
uint32_t crc(uint32_t c, const uint8_t* p, uint32_t n) { return checksum(c, p, n, 0xEDB88320); }
uint32_t crc_c(uint32_t c, const uint8_t* p, uint32_t n) { return checksum(c, p, n, 0x82F63B78); }
void sha1(uint32_t* state, const uint8_t* p) {
    uint32_t w[80], a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
    for (int n = 0; n < 80; ++n) w[n] = n < 16 ? from_big(p + 4 * n) : turn_left(w[n - 3] ^ w[n - 8] ^ w[n - 14] ^ w[n - 16], 1);
    for (int n = 0; n < 80; ++n) {
        const uint32_t f = n < 20 ? (b & c) | (~b & d) : n >= 40 && n < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d, t = turn_left(a, 5) + f + e + kOldRounds[n / 20] + w[n];
        e = d, d = c, c = turn_left(b, 30), b = a, a = t;
    }
    state[0] += a, state[1] += b, state[2] += c, state[3] += d, state[4] += e;
}
void sha256(uint32_t* state, const uint8_t* p) {
    uint32_t w[64], v[8];
    for (int n = 0; n < 8; ++n) v[n] = state[n];
    for (int n = 0; n < 64; ++n) {
        if (n < 16) { w[n] = from_big(p + 4 * n); continue; }
        const uint32_t x = w[n - 15], y = w[n - 2];
        w[n] = w[n - 16] + w[n - 7] + (turn_right(x, 7) ^ turn_right(x, 18) ^ x >> 3) + (turn_right(y, 17) ^ turn_right(y, 19) ^ y >> 10);
    }
    for (int n = 0; n < 64; ++n) {
        const uint32_t t = v[7] + (turn_right(v[4], 6) ^ turn_right(v[4], 11) ^ turn_right(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + kRounds[n] + w[n];
        const uint32_t u = (turn_right(v[0], 2) ^ turn_right(v[0], 13) ^ turn_right(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        for (int k = 7; k > 0; --k) v[k] = v[k - 1];
        v[4] += t;
        v[0] = t + u;
    }
    for (int n = 0; n < 8; ++n) state[n] += v[n];
}
void encrypt(const uint8_t (&keys)[11][16], const uint8_t* from, uint8_t* to) {
    uint8_t v[16], t[16];
    for (int n = 0; n < 16; ++n) v[n] = from[n] ^ keys[0][n];
    for (int round = 1; round < 11; ++round) {
        for (int n = 0; n < 16; ++n) t[n] = boxes().there[v[(n + 4 * (n & 3)) & 15]];
        for (int c = 0; c < 16; c += 4) for (int n = 0; n < 4; ++n)
            v[c + n] = uint8_t((round == 10 ? t[c + n] : times(t[c + n], 2) ^ times(t[c + ((n + 1) & 3)], 3) ^ t[c + ((n + 2) & 3)] ^ t[c + ((n + 3) & 3)]) ^ keys[round][c + n]);
    }
    __builtin_memcpy(to, v, 16);
}
void decrypt(const uint8_t (&keys)[11][16], const uint8_t* from, uint8_t* to) {
    uint8_t v[16], t[16];
    for (int n = 0; n < 16; ++n) v[n] = from[n] ^ keys[10][n];
    for (int round = 9; round >= 0; --round) {
        for (int n = 0; n < 16; ++n) t[(n + 4 * (n & 3)) & 15] = boxes().back[v[n]];
        for (int n = 0; n < 16; ++n) t[n] ^= keys[round][n];
        for (int c = 0; c < 16; c += 4) for (int n = 0; n < 4; ++n)
            v[c + n] = round == 0 ? t[c + n] : uint8_t(times(t[c + n], 14) ^ times(t[c + ((n + 1) & 3)], 11) ^ times(t[c + ((n + 2) & 3)], 13) ^ times(t[c + ((n + 3) & 3)], 9));
    }
    __builtin_memcpy(to, v, 16);
}
void without_carries(uint64_t a, uint64_t b, uint64_t* to) {
    unsigned __int128 r = 0;
    for (int n = 0; n < 64; ++n) if (b >> n & 1) r ^= (unsigned __int128)a << n;
    to[0] = uint64_t(r), to[1] = uint64_t(r >> 64);
}
#endif

// A message in blocks of 64 bytes, with the 1 behind it and its length at the end.
template <class Block> void digest(const uint8_t* p, uint32_t size, Block block) {
    uint8_t last[128] = {};
    uint32_t left = size;
    for (; left >= 64; left -= 64, p += 64) block(p);
    for (uint32_t n = 0; n < left; ++n) last[n] = p[n];
    last[left] = 0x80;
    const uint32_t blocks = left < 56 ? 1 : 2;
    for (int n = 0; n < 8; ++n) last[blocks * 64 - 1 - uint32_t(n)] = uint8_t(uint64_t(size) * 8 >> (8 * n));
    for (uint32_t n = 0; n < blocks; ++n) block(last + 64 * n);
}
void say_bytes(const char* name, const uint8_t* p, int n) {
    char text[80];
    for (int k = 0; k < n; ++k) text[2 * k] = "0123456789abcdef"[p[k] >> 4], text[2 * k + 1] = "0123456789abcdef"[p[k] & 15];
    text[2 * n] = 0;
    say("%s %s\n", name, text);
}

}  // namespace

SUBJECT(hashes) {
    uint8_t data[1000];
    Random random(77);
    for (uint8_t& v : data) v = uint8_t(random.next());
    static const uint8_t kNine[] = "123456789", kText[] = "abc";
    say("crc32 %x, crc32c %x\n", ~crc(~0u, kNine, 9), ~crc_c(~0u, kNine, 9));           // cbf43926, e3069283
    for (const uint32_t n : {0u, 1u, 7u, 64u, 119u, 1000u}) {
        uint32_t s[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
        uint32_t t[8] = {0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19};
        const uint8_t* const p = n == 7 ? kText : data;                                 // "abc": a9993e36..., ba7816bf...
        const uint32_t size = n == 7 ? 3 : n;
        digest(p, size, [&](const uint8_t* block) { sha1(s, block); });
        digest(p, size, [&](const uint8_t* block) { sha256(t, block); });
        say("%u bytes: %x %x, sha1 %x %x %x %x %x\n", size, crc(1, p, size), crc_c(1, p, size), s[0], s[1], s[2], s[3], s[4]);
        say("    sha256 %x %x %x %x %x %x %x %x\n", t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7]);
    }
    uint8_t key[16], plain[16], keys[11][16], coded[16], again[16];
    for (int n = 0; n < 16; ++n) key[n] = uint8_t(n), plain[n] = uint8_t(n * 17);
    expand(key, keys);
    say_bytes("last key", keys[10], 16);                                                // 13111d7fe3944a17f307a78b4d2b30c5
    encrypt(keys, plain, coded);
    say_bytes("aes", coded, 16);                                                        // 69c4e0d86a7b0430d8cdb78070b4c55a
    decrypt(keys, coded, again);
    say_bytes("and back", again, 16);
    for (int round = 0; round < 50; ++round) encrypt(keys, coded, coded), decrypt(keys, data + 16 * round, again);
    say_bytes("fifty times", coded, 16);
    say_bytes("the other way", again, 16);
    Sum products;
    for (int n = 0; n < 100; ++n) {
        uint64_t r[2];
        without_carries(random.next64(), random.next64() >> (n & 63), r);
        products.add(r[0]);
        products.add(r[1]);
    }
    say("products without carries %lx\n", products.value);
}
