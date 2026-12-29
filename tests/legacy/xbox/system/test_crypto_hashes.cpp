// SHA-1, HMAC and RC4 against published examples: FIPS 180, RFC 2202, RFC 6229 and the well known ones of RC4.
#include "test_core.hpp"

#include <algorithm>

using namespace core_test;

static std::string hex(Console& c, uint32_t address, uint32_t bytes) {
    std::string s;
    for (uint32_t n = 0; n < bytes; ++n) for (const int shift : {4, 0}) s += "0123456789abcdef"[c.byte(address + n) >> shift & 15];
    return s;
}
static uint32_t filled(Console& c, uint32_t bytes, uint8_t value) {
    const uint32_t at = c.memory(bytes);
    std::memset(c.k.ptr<char>(at), value, bytes);
    return at;
}
static bool same(const std::string& a, const char* b) {
    if (a != b) std::printf("  it is %s\n", a.c_str());
    return a == b;
}

TEST_CASE(sha1) {
    Console c;
    const uint32_t context = filled(c, 116 + 4, 0xEE), digest = c.memory(20);
    // In pieces of any size the digest is the same.
    const auto sum = [&](std::string_view text, uint32_t piece) {
        const uint32_t at = c.string(text);
        c.call("XcSHAInit", {context});
        for (uint32_t n = 0; n < text.size(); n += piece) c.call("XcSHAUpdate", {context, at + n, std::min(piece, uint32_t(text.size()) - n)});
        c.call("XcSHAFinal", {context, digest});
        return hex(c, digest, 20);
    };
    CHECK(same(sum("", 1), "da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    for (const uint32_t piece : {1u, 2u, 100u}) CHECK(same(sum("abc", piece), "a9993e364706816aba3e25717850c26c9cd0d89d"));
    for (const uint32_t piece : {1u, 7u, 55u, 56u}) CHECK(same(sum("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", piece), "84983e441c3bd26ebaae4aa1f95129e5e54670f1"));
    for (const uint32_t piece : {1'000'000u, 64u, 4095u}) CHECK(same(sum(std::string(1'000'000, 'a'), piece), "34aa973cd4c4daa4f61eeb2bdbad27316534016f"));
    CHECK_EQ(c.word(context + 116), 0xEEEEEEEEu);           // 116 bytes of the title's are used, and no more

    // Every length around the ends of the blocks: the digests of the bytes 0, 1, 2... of 0 to 200 of them, and the digest of all those.
    const uint32_t text = c.memory(200), all = c.memory(201 * 20);
    for (uint32_t n = 0; n < 200; ++n) c.byte(text + n) = uint8_t(n);
    c.call("XcSHAInit", {context});
    for (uint32_t n = 0; n <= 200; ++n) {                   // XcSHAFinal leaves the context ready for the next one
        c.call("XcSHAUpdate", {context, text, n});
        c.call("XcSHAFinal", {context, all + n * 20});
    }
    c.call("XcSHAUpdate", {context, all, 201 * 20});
    c.call("XcSHAFinal", {context, digest});
    CHECK(same(hex(c, digest, 20), "30f906e3c78b841ee4b73d0cb2850660435758b3"));
}

TEST_CASE(hmac) {
    Console c;
    const uint32_t digest = c.memory(20);
    const auto code = [&](uint32_t key, uint32_t key_bytes, uint32_t text, uint32_t bytes, uint32_t split) {
        c.call("XcHMAC", {key, key_bytes, text, split, text + split, bytes - split, digest});
        return hex(c, digest, 20);
    };
    for (const uint32_t split : {0u, 3u, 8u}) CHECK(same(code(filled(c, 20, 0x0B), 20, c.string("Hi There"), 8, split), "b617318655057264e28bc0b6fb378c8ef146be00"));
    CHECK(same(code(c.string("Jefe"), 4, c.string("what do ya want for nothing?"), 28, 28), "effcdf6ae5eb2fa2d27416d5f184df9c259a7c79"));
    CHECK(same(code(filled(c, 20, 0xAA), 20, filled(c, 50, 0xDD), 50, 25), "125d7342b9ac11cd91a39af48aa17b4f63f175d3"));
    const uint32_t key = c.memory(25);
    for (uint32_t n = 0; n < 25; ++n) c.byte(key + n) = uint8_t(n + 1);
    CHECK(same(code(key, 25, filled(c, 50, 0xCD), 50, 1), "4c9007f4026250c6bc8414f9bf50c86c2d7235da"));
    CHECK(same(code(filled(c, 20, 0x0C), 20, c.string("Test With Truncation"), 20, 20), "4c1a03424b55e07fe7f27be1d58bb9324a9a5a04"));
    // RFC 2202 has aa4ae5e1... here, for a key that is hashed first. The kernel uses its first 64 bytes.
    CHECK(same(code(filled(c, 80, 0xAA), 80, c.string("Test Using Larger Than Block-Size Key - Hash Key First"), 54, 20), "070a98992c4c1a83474cb780fc564608df3cf503"));
    CHECK(same(code(filled(c, 64, 0xAA), 64, c.string("Test Using Larger Than Block-Size Key - Hash Key First"), 54, 20), "070a98992c4c1a83474cb780fc564608df3cf503"));
    c.call("XcHMAC", {0, 0, 0, 0, 0, 0, digest});           // of nothing with no key
    CHECK(same(hex(c, digest, 20), "fbdb1d1b18aa6c08324b7d64b71fb76370690e1d"));
}

TEST_CASE(rc4) {
    Console c;
    const uint32_t state = filled(c, 260, 0xEE);
    const auto crypt = [&](std::string_view key, std::string_view text) {
        const uint32_t at = c.string(text);
        c.call("XcRC4Key", {state, uint32_t(key.size()), c.string(key)});
        c.call("XcRC4Crypt", {state, uint32_t(text.size()), at});
        const std::string s = hex(c, at, uint32_t(text.size()));
        c.call("XcRC4Key", {state, uint32_t(key.size()), c.string(key)});               // and back, in two pieces
        c.call("XcRC4Crypt", {state, 2, at});
        c.call("XcRC4Crypt", {state, uint32_t(text.size()) - 2, at + 2});
        CHECK(std::memcmp(c.k.ptr<char>(at), text.data(), text.size()) == 0);
        return s;
    };
    CHECK(same(crypt("Key", "Plaintext"), "bbf316e8d940af0ad3"));
    CHECK(same(crypt("Wiki", "pedia"), "1021bf0420"));
    CHECK(same(crypt("Secret", "Attack at dawn"), "45a01f645fc35b383552544b9bf5"));
    CHECK(c.byte(state + 257) != 0xEE || c.byte(state + 256) != 0xEE);
    CHECK(c.byte(state + 258) == 0xEE && c.byte(state + 259) == 0xEE);                  // 258 bytes: the table and two places in it

    const uint32_t zeros = c.memory(4112);
    c.call("XcRC4Key", {state, 5, c.string("\x01\x02\x03\x04\x05")});
    c.call("XcRC4Crypt", {state, 4112, zeros});
    CHECK(same(hex(c, zeros, 16), "b2396305f03dc027ccc3524a0a1118a8"));
    CHECK(same(hex(c, zeros + 4096, 16), "ff25b58995996707e51fbdf08b34d875"));
}

TEST_MAIN_BEGIN
    RUN(sha1);
    RUN(hmac);
    RUN(rc4);
TEST_MAIN_END
