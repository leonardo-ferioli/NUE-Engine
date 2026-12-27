// Rotates, tables of bytes, carries: CRC-32, Adler-32, SHA-1, and a block cipher both ways.
#include "programs.h"

static u8 data[1500];

static APART void fill(u32 seed) {
    Random r = {seed};
    for (i32 n = 0; n < COUNT(data); ++n) data[n] = (u8)next_random(&r);
}

static u32 table[256];
static APART u32 crc32(const u8* p, u32 n) {
    if (!table[1]) for (u32 k = 0; k < 256; ++k) { u32 c = k; for (int b = 0; b < 8; ++b) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; table[k] = c; }
    u32 c = ~0u;
    while (n--) c = table[(c ^ *p++) & 0xFF] ^ c >> 8;
    return ~c;
}
static APART u32 adler32(const u8* p, u32 n) {
    u32 a = 1, b = 0;
    while (n--) { a = (a + *p++) % 65521; b = (b + a) % 65521; }
    return b << 16 | a;
}

static u32 rol(u32 v, int by) { return v << by | v >> (32 - by); }
static void sha1_block(u32 h[5], const u8* p) {
    u32 w[80];
    for (int n = 0; n < 16; ++n) w[n] = (u32)p[4 * n] << 24 | (u32)p[4 * n + 1] << 16 | (u32)p[4 * n + 2] << 8 | p[4 * n + 3];
    for (int n = 16; n < 80; ++n) w[n] = rol(w[n - 3] ^ w[n - 8] ^ w[n - 14] ^ w[n - 16], 1);
    u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int n = 0; n < 80; ++n) {
        u32 f, k;
        if (n < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
        else if (n < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (n < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        const u32 t = rol(a, 5) + f + e + k + w[n];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}
static APART void sha1(const u8* p, u32 n, u32 h[5]) {
    u8 last[128];
    h[0] = 0x67452301; h[1] = 0xEFCDAB89; h[2] = 0x98BADCFE; h[3] = 0x10325476; h[4] = 0xC3D2E1F0;
    const u64 bits = (u64)n * 8;
    for (; n >= 64; n -= 64, p += 64) sha1_block(h, p);
    u32 size = n < 56 ? 64 : 128;
    for (u32 k = 0; k < size; ++k) last[k] = k < n ? p[k] : k == n ? 0x80 : 0;
    for (int k = 0; k < 8; ++k) last[size - 1 - k] = (u8)(bits >> 8 * k);
    sha1_block(h, last);
    if (size == 128) sha1_block(h, last + 64);
}

static APART void encipher(u32 v[2], const u32 key[4]) {
    u32 a = v[0], b = v[1], sum = 0;
    for (int n = 0; n < 32; ++n) {
        a += ((b << 4 ^ b >> 5) + b) ^ (sum + key[sum & 3]);
        sum += 0x9E3779B9;
        b += ((a << 4 ^ a >> 5) + a) ^ (sum + key[sum >> 11 & 3]);
    }
    v[0] = a; v[1] = b;
}
static APART void decipher(u32 v[2], const u32 key[4]) {
    u32 a = v[0], b = v[1], sum = 0x9E3779B9u * 32;
    for (int n = 0; n < 32; ++n) {
        b -= ((a << 4 ^ a >> 5) + a) ^ (sum + key[sum >> 11 & 3]);
        sum -= 0x9E3779B9;
        a -= ((b << 4 ^ b >> 5) + b) ^ (sum + key[sum & 3]);
    }
    v[0] = a; v[1] = b;
}

void checksums(void) {
    static const u32 sizes[] = {0, 1, 3, 55, 56, 63, 64, 65, 119, 120, 1500};
    for (i32 n = 0; n < COUNT(sizes); ++n) {
        u32 h[5];
        fill(sizes[n] + 1);
        put_number((i32)sizes[n]);
        put_line(" crc", crc32(data, sizes[n]));
        put_line(" adler", adler32(data, sizes[n]));
        sha1(data, sizes[n], h);
        for (int k = 0; k < 5; ++k) put_hex(h[k]);
        put_char('\n');
    }
    const u32 key[4] = {0x00010203, 0x04050607, 0x08090A0B, 0x0C0D0E0F};
    u32 v[2] = {0x41424344, 0x45464748};
    for (int n = 0; n < 50; ++n) encipher(v, key);
    put_line("cipher", v[0]);
    put_line("cipher", v[1]);
    for (int n = 0; n < 50; ++n) decipher(v, key);
    put_line("back", v[0]);
    put_line("back", v[1]);
}
