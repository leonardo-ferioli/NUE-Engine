// RSA. The key is an example made for this file, with the generator of a script and for nothing else; what it gives was computed with whole numbers in Python. "console" marks
// what xbox_kernel_test_suite has from one.
#include "test_core.hpp"

#include <algorithm>

using namespace core_test;

// 512 bits, in the kernel's layout: "RSA2", room for the modulus in bytes, bits, the number of its last byte, the public exponent; the modulus, the two primes, the private
// exponent modulo each of them, the coefficient, the private exponent.
static constexpr uint32_t kKey[] = {
    0x32415352, 0x00000048, 0x00000200, 0x0000003F, 0x00010001, 0x83CCBADD, 0x3EE2FC8C, 0xEE9A7B9E, 0x7F2CA74B, 0x3F3B61D8, 0x0F042DDF, 0xD9E84145,
    0x78E621F3, 0x0F70AEA2, 0xE8C29D83, 0xFE1D3172, 0x0498FFFE, 0xEF530C4C, 0xB7540C75, 0xA2FA3FEA, 0xBBD0614E, 0x00000000, 0x00000000, 0xBA98494F,
    0xD425380A, 0x8F72EA1E, 0xC32C3895, 0x8129704C, 0xB589A2FE, 0x1E6CAD30, 0xE61E7D58, 0x00000000, 0xAF059613, 0xBC84F01B, 0x34D5701F, 0x1E4A72F9,
    0x182CD7FC, 0x3555B407, 0xFA6F9278, 0xD0EFDB27, 0x00000000, 0x71D92DA7, 0xFB0314B6, 0xDE6863AB, 0x1C2E9863, 0xBA0A0DE3, 0xF94FDC57, 0x8173E73B,
    0x3EE23414, 0x00000000, 0x9D54FDEB, 0xA3AD876A, 0x51E3570D, 0x54511AB5, 0xA9C866F0, 0x05929101, 0x534BAD43, 0x786C5687, 0x00000000, 0x5AE73788,
    0x107EA6EA, 0xE5C9F1F8, 0x8826691F, 0x02B3F6FD, 0xD727B6B7, 0x9C70F984, 0x77030B95, 0x00000000, 0x6116C179, 0x25100CA5, 0xD047B494, 0x0EADA2F9,
    0x40FEEDC5, 0xA0DDE37F, 0x392DFAEE, 0x7B62DDDE, 0x48E4B4A3, 0xEBF864D0, 0x93962F23, 0x52507940, 0xD940F31D, 0x5BB5F231, 0xE73E12BA, 0xB1166049,
    0x00000000, 0x00000000,
};
static constexpr uint32_t kRoom = 72, kModulusEnd = 5 + kRoom / 4;                      // in bytes, in words

static std::string hex(Console& c, uint32_t address, uint32_t bytes) {
    std::string s;
    for (uint32_t n = 0; n < bytes; ++n) for (const int shift : {4, 0}) s += "0123456789abcdef"[c.byte(address + n) >> shift & 15];
    return s;
}
static uint32_t bytes_of(Console& c, std::string_view digits, uint32_t room = 0) {
    const uint32_t at = c.memory(std::max(room, uint32_t(digits.size() / 2)));
    const auto value = [](char d) { return uint32_t(d <= '9' ? d - '0' : (d | 32) - 'a' + 10); };
    for (size_t n = 0; n < digits.size() / 2; ++n) c.byte(at + uint32_t(n)) = uint8_t(value(digits[2 * n]) << 4 | value(digits[2 * n + 1]));
    return at;
}
static uint32_t words_of(Console& c, std::span<const uint32_t> words) {
    const uint32_t at = c.memory(uint32_t(words.size()) * 4);
    for (size_t n = 0; n < words.size(); ++n) c.word(at + uint32_t(n) * 4) = words[n];
    return at;
}
static uint32_t private_key(Console& c) { return words_of(c, kKey); }
static uint32_t public_key(Console& c) {
    const uint32_t at = words_of(c, std::span(kKey).first(kModulusEnd));
    c.word(at) = 0x31415352;                                // "RSA1"
    return at;
}
static bool same(const std::string& a, const char* b) {
    if (a != b) std::printf("  it is %s\n", a.c_str());
    return a == b;
}

TEST_CASE(both_ways) {
    Console c;
    const uint32_t open = public_key(c), secret = private_key(c), text = c.memory(kRoom), out = c.memory(kRoom + 4), back = c.memory(kRoom + 4);
    std::memcpy(c.k.ptr<char>(text), "NUE", 3);
    c.word(out + kRoom) = c.word(back + kRoom) = 0x23232323;
    c.word(out + kRoom - 4) = 0x23232323;
    CHECK_EQ(c.call("XcPKEncPublic", {open, text, out}), 1u);
    CHECK(same(hex(c, out, kRoom), "ddd38e0939fe13c06ccd44f7bffc28f89e922dbc8042b992990e3f8a9566a243bcfbca782dd349dce25eab308f106024e1bdeb0305976aa59c1bee34809b973e0000000000000000"));
    CHECK_EQ(c.call("XcPKDecPrivate", {secret, out, back}), 1u);
    CHECK(std::memcmp(c.k.ptr<char>(back), c.k.ptr<char>(text), kRoom) == 0);
    CHECK(c.word(out + kRoom) == 0x23232323 && c.word(back + kRoom) == 0x23232323);     // as wide as the key and no wider
    CHECK_EQ(c.call("XcPKEncPublic", {open, out, out}), 1u);                            // over itself, and the other way round
    CHECK_EQ(c.call("XcPKDecPrivate", {secret, out, out}), 1u);
    CHECK_EQ(c.call("XcPKDecPrivate", {secret, out, out}), 1u);
    CHECK(std::memcmp(c.k.ptr<char>(out), c.k.ptr<char>(text), kRoom) == 0);

    // The largest number there is below the modulus, and texts with something in every byte.
    for (uint32_t n = 0; n < 16; ++n) c.word(text + n * 4) = kKey[5 + n];
    c.word(text) -= 1;
    CHECK_EQ(c.call("XcPKEncPublic", {open, text, out}), 1u);
    CHECK(std::memcmp(c.k.ptr<char>(out), c.k.ptr<char>(text), kRoom) == 0);            // -1 to an odd power
    for (uint32_t round = 1; round < 20; ++round) {
        for (uint32_t n = 0; n < 16; ++n) c.word(text + n * 4) = (n + 1) * round * 0x9E3779B9u;
        c.word(text + 60) &= 0x7FFFFFFF;
        CHECK_EQ(c.call("XcPKDecPrivate", {secret, text, out}), 1u);
        CHECK_EQ(c.call("XcPKEncPublic", {open, out, back}), 1u);
        CHECK(std::memcmp(c.k.ptr<char>(back), c.k.ptr<char>(text), kRoom) == 0);
    }
}

// The width of the work comes from the bits, and not from the room: 384 bits are 56 bytes, whatever the modulus has above them.
TEST_CASE(fewer_bits) {
    Console c;
    const uint32_t open = public_key(c), text = c.memory(kRoom), out = c.memory(kRoom);
    std::memcpy(c.k.ptr<char>(text), "NUE", 3);
    std::memset(c.k.ptr<char>(out), '#', kRoom);
    c.word(open + 8) = 384;
    CHECK_EQ(c.call("XcPKEncPublic", {open, text, out}), 1u);
    CHECK(same(hex(c, out, 56), "9a7aaf1f20d969fb4626459faa19997d8091947fdd98af5218f25c70225f074c1f53d9362fa0a65be08e1c36dac2a80f9c108ff1a30d1a45"));
    CHECK_EQ(c.word(out + 56), 0x23232323u);
}

TEST_CASE(no_key) {
    Console c;
    const uint32_t open = public_key(c), secret = private_key(c), text = c.memory(kRoom), out = c.memory(kRoom);
    std::memset(c.k.ptr<char>(out), '#', kRoom);
    CHECK_EQ(c.call("XcPKGetKeyLen", {open}), kRoom);
    CHECK_EQ(c.call("XcPKGetKeyLen", {secret}), kRoom);
    CHECK_EQ(c.call("XcPKEncPublic", {secret, text, out}), 0u);                         // console: each function has its key, and says no to the other
    CHECK_EQ(c.call("XcPKDecPrivate", {open, text, out}), 0u);
    c.word(open) = 0xCCCCCCCC;
    c.word(open + 4) = 0xCCCCCCCC;
    CHECK_EQ(c.call("XcPKEncPublic", {open, text, out}), 0u);                           // console
    CHECK_EQ(c.call("XcPKGetKeyLen", {open}), 0xCCCCCCCCu);                             // console: it does not look
    CHECK_EQ(c.word(out), 0x23232323u);
    const uint32_t wild = public_key(c);
    c.word(wild + 8) = 0x40000000;
    CHECK_EQ(c.call("XcPKEncPublic", {wild, text, out}), 0u);
    CHECK(c.said("an RSA key at") && c.word(out) == 0x23232323);
}

TEST_CASE(signatures) {
    Console c;
    const uint32_t open = public_key(c), digest = bytes_of(c, "a9993e364706816aba3e25717850c26c9cd0d89d"), other = bytes_of(c, "a9993e364706816aba3e25717850c26c9cd0d89c");
    // The algorithm's name with an empty parameter, without one, and no name.
    static constexpr const char* kSignatures[] = {
        "a09e7264ac6049c85db5a3b8b870df7b8921b3d563f8873ec6413f0b83a181a61870b9b855b87ff0c665cee60b101c30b1216ea84b627ecb2b1e8c9e07021757",
        "af33617dbf1bd4a7995be09ff0c134530c8b1ecb99cb13263a92ddeb3b29536b5722893e596df48227d5a7e7e5b01dc860e408b0a86183e2a412be7eb491ac05",
        "20a8221ee9983bb4fb4c4e09b812f71f40c932a883a44f486a1dad093a9e6d417aff40626d64d60d92f0f9f59efd16995640a0d647c9d7496f98a0472f423b3f",
    };
    for (const char* text : kSignatures) {
        const uint32_t signature = bytes_of(c, text, 80);
        std::memset(c.k.ptr<char>(signature + 64), 0xEE, 16);                           // what lies behind it is not of it
        CHECK_EQ(c.call("XcVerifyPKCS1Signature", {signature, open, digest}) & 0xFF, 1u);
        CHECK_EQ(c.call("XcVerifyPKCS1Signature", {signature, open, other}) & 0xFF, 0u);
        for (const uint32_t at : {0u, 31u, 63u}) {
            c.byte(signature + at) ^= 1;
            CHECK_EQ(c.call("XcVerifyPKCS1Signature", {signature, open, digest}) & 0xFF, 0u);
            c.byte(signature + at) ^= 1;
        }
    }
    CHECK_EQ(c.call("XcVerifyPKCS1Signature", {c.memory(80), open, digest}) & 0xFF, 0u);
    CHECK_EQ(c.call("XcVerifyPKCS1Signature", {bytes_of(c, kSignatures[0], 80), private_key(c), digest}) & 0xFF, 0u);
}

// What a title signs here with its own key is good here.
TEST_CASE(signed_here) {
    Console c;
    const uint32_t block = c.memory(kRoom), digest = c.memory(20), context = c.memory(116), signature = c.memory(kRoom);
    c.call("XcSHAInit", {context});
    c.call("XcSHAUpdate", {context, c.string("a saved game"), 12});
    c.call("XcSHAFinal", {context, digest});
    std::memset(c.k.ptr<char>(block), 0xFF, 64);
    for (uint32_t n = 0; n < 20; ++n) c.byte(block + n) = c.byte(digest + 19 - n);
    c.byte(block + 20) = 0;
    c.byte(block + 62) = 1;
    c.byte(block + 63) = 0;
    CHECK_EQ(c.call("XcPKDecPrivate", {private_key(c), block, signature}), 1u);
    CHECK_EQ(c.call("XcVerifyPKCS1Signature", {signature, public_key(c), digest}) & 0xFF, 1u);
    // Another shape of padding is none: a byte that is not FF, a 2 in the place of the 1.
    for (const uint32_t at : {40u, 62u}) {
        const uint8_t was = c.byte(block + at);
        c.byte(block + at) = 2;
        CHECK_EQ(c.call("XcPKDecPrivate", {private_key(c), block, signature}), 1u);
        CHECK_EQ(c.call("XcVerifyPKCS1Signature", {signature, public_key(c), digest}) & 0xFF, 0u);
        c.byte(block + at) = was;
    }
}

TEST_CASE(powers) {
    Console c;
    const auto power = [&](std::span<const uint32_t> b, std::span<const uint32_t> e, std::span<const uint32_t> m) {
        const uint32_t out = c.memory(uint32_t(m.size()) * 4 + 4);
        c.word(out + uint32_t(m.size()) * 4) = 0x23232323;
        CHECK_EQ(c.call("XcModExp", {out, words_of(c, b), words_of(c, e), words_of(c, m), uint32_t(m.size())}), 1u);
        CHECK_EQ(c.word(out + uint32_t(m.size()) * 4), 0x23232323u);
        std::vector<uint32_t> r;
        for (uint32_t n = 0; n < m.size(); ++n) r.push_back(c.word(out + n * 4));
        return r;
    };
    using Words = std::vector<uint32_t>;
    CHECK(power(Words{0x10}, Words{0x20}, Words{0x30}) == Words{0x10});                 // console
    CHECK(power(Words{7}, Words{0}, Words{5}) == Words{1});
    CHECK(power(Words{7}, Words{0}, Words{1}) == Words{0});
    CHECK(power(Words{0}, Words{3}, Words{5}) == Words{0});
    // Divisions whose first guess at a digit is one too many, twice.
    CHECK((power(Words{2, 0xFFFFFFFF, 0x80000000, 0xFFFFFFFE}, Words{1, 0, 0, 0}, Words{1, 0xFFFFFFFE, 1, 0}) == Words{0x40000003, 0xFFFFFFFD, 1, 0}));
    CHECK((power(Words{0x246257AA, 0xCEB8E6F2, 0, 0x80000001}, Words{1, 0, 0, 0}, Words{0xFFFFFFFE, 0, 0x80000001, 0}) == Words{0x246257A8, 0xCEB8E6F5, 0x80000000, 0}));
    CHECK((power(Words{1, 2, 0xFFFFFFFE}, Words{1, 0, 0}, Words{0x7FFFFFFF, 1, 0x7FFFFFFF}) == Words{0x80000002, 0, 0x7FFFFFFF}));
    CHECK_EQ(c.call("XcModExp", {c.memory(4), words_of(c, Words{2}), words_of(c, Words{2}), c.memory(4), 1}), 0u);

    // Numbers of many lengths, odd and even moduli, one after the other into one digest.
    const uint32_t context = c.memory(116), digest = c.memory(20);
    c.call("XcSHAInit", {context});
    uint32_t seed = 2001;
    for (const size_t words : {1u, 2u, 3u, 5u, 8u, 16u, 33u, 64u}) {
        Words n[3];
        for (Words& w : n) for (size_t i = 0; i < words; ++i) w.push_back(seed = seed * 1664525 + 1013904223);
        const Words r = power(n[0], n[1], n[2]);
        c.call("XcSHAUpdate", {context, words_of(c, r), uint32_t(r.size()) * 4});
    }
    c.call("XcSHAFinal", {context, digest});
    CHECK(same(hex(c, digest, 20), "f01e53de34e0d1b87cfefa0c5b6756390163f97a"));
}

TEST_MAIN_BEGIN
    RUN(both_ways);
    RUN(fewer_bits);
    RUN(no_key);
    RUN(signatures);
    RUN(signed_here);
    RUN(powers);
TEST_MAIN_END
