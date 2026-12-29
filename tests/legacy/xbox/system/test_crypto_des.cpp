// DES and triple DES: published examples, and what a console gave to xbox_kernel_test_suite ("console": the SHA-1 of its results).
#include "test_core.hpp"

using namespace core_test;

static constexpr uint32_t kDes = 0, kDes3 = 1, kDecrypt = 0, kEncrypt = 1, kNeither = 0xFFFFFFFF;

static uint32_t bytes_of(Console& c, std::string_view digits) {
    const uint32_t at = c.memory(uint32_t(digits.size() / 2));
    const auto value = [](char d) { return uint32_t(d <= '9' ? d - '0' : (d | 32) - 'a' + 10); };
    for (size_t n = 0; n < digits.size() / 2; ++n) c.byte(at + uint32_t(n)) = uint8_t(value(digits[2 * n]) << 4 | value(digits[2 * n + 1]));
    return at;
}
static std::string hex(Console& c, uint32_t address, uint32_t bytes) {
    std::string s;
    for (uint32_t n = 0; n < bytes; ++n) for (const int shift : {4, 0}) s += "0123456789abcdef"[c.byte(address + n) >> shift & 15];
    return s;
}
static std::string digest_of(Console& c, uint32_t address, uint32_t bytes) {
    const uint32_t context = c.memory(116), digest = c.memory(20);
    c.call("XcSHAInit", {context});
    c.call("XcSHAUpdate", {context, address, bytes});
    c.call("XcSHAFinal", {context, digest});
    return hex(c, digest, 20);
}
static bool same(const std::string& a, const char* b) {
    if (a != b) std::printf("  it is %s\n", a.c_str());
    return a == b;
}
static uint32_t table_of(Console& c, uint32_t cipher, uint32_t key) {
    const uint32_t table = c.memory(cipher ? 384 : 128);
    c.call("XcKeyTable", {cipher, table, key});
    return table;
}
// The keys 10 11..17, 20..27 and 30..37, with their parity.
static uint32_t keys(Console& c) {
    const uint32_t at = c.memory(24);
    for (uint32_t n = 0; n < 24; ++n) c.byte(at + n) = uint8_t(((n / 8 + 1) << 4) + n % 8);
    c.call("XcDESKeyParity", {at, 24});
    return at;
}

TEST_CASE(keys_and_tables) {
    Console c;
    const uint32_t key = keys(c);
    CHECK(same(hex(c, key, 8), "1010131315151616"));
    const uint32_t odd = bytes_of(c, "00017FFE80FF5500");
    c.call("XcDESKeyParity", {odd, 7});
    CHECK(same(hex(c, odd, 8), "01017ffe80fe5400"));        // seven bytes: the last one is as it was
    CHECK(same(digest_of(c, table_of(c, kDes, key), 128), "f445751abde0893bd86f5d02f387831f7db839c4"));          // console
    CHECK(same(digest_of(c, table_of(c, kDes3, key), 384), "c2cd963a00633382eb7c25788e4e47a652721fec"));         // console
}

TEST_CASE(published_blocks) {
    Console c;
    const uint32_t out = c.memory(24);
    const auto both_ways = [&](std::string_view key, std::string_view plain, const char* secret) {
        const uint32_t cipher = key.size() == 16 ? kDes : kDes3, table = table_of(c, cipher, bytes_of(c, key)), in = bytes_of(c, plain), bytes = uint32_t(plain.size() / 2);
        for (uint32_t n = 0; n < bytes; n += 8) c.call("XcBlockCrypt", {cipher, out + n, in + n, table, kEncrypt});
        CHECK(same(hex(c, out, bytes), secret));
        for (uint32_t n = 0; n < bytes; n += 8) c.call("XcBlockCrypt", {cipher, out + n, out + n, table, kDecrypt});                               // over itself
        CHECK(std::memcmp(c.k.ptr<char>(out), c.k.ptr<char>(in), bytes) == 0);
    };
    both_ways("133457799BBCDFF1", "0123456789ABCDEF", "85e813540f0ab405");
    both_ways("0101010101010101", "0000000000000000", "8ca64de9c1b123a7");
    both_ways("0123456789ABCDEF23456789ABCDEF01456789ABCDEF0123", "5468652071756663" "6B2062726F776E20" "666F78206A756D70", "a826fd8ce53b855fcce21c8112256fe668d5c05dd9b6b900");   // SP 800-67
}

// The tables of NIST SP 800-17: one bit of the text, one bit of the key.
TEST_CASE(known_answers) {
    Console c;
    const uint32_t block = c.memory(8), key = bytes_of(c, "0101010101010101"), results = c.memory(64 * 8);
    uint32_t table = table_of(c, kDes, key);
    for (uint32_t bit = 0; bit < 64; ++bit) {
        std::memset(c.k.ptr<char>(block), 0, 8);
        c.byte(block + bit / 8) = uint8_t(0x80 >> bit % 8);
        c.call("XcBlockCrypt", {kDes, results + bit * 8, block, table, kEncrypt});
    }
    CHECK(same(hex(c, results, 8), "95f8a5e5dd31d900"));
    CHECK(same(digest_of(c, results, 64 * 8), "6ec771202832891fd191081f424156f5ce3564e3"));
    std::memset(c.k.ptr<char>(block), 0, 8);
    uint32_t n = 0;
    for (uint32_t bit = 0; bit < 64; ++bit) {
        if (bit % 8 == 7) continue;
        std::memset(c.k.ptr<char>(key), 0, 8);
        c.byte(key + bit / 8) = uint8_t(0x80 >> bit % 8);
        c.call("XcDESKeyParity", {key, 8});
        table = table_of(c, kDes, key);
        c.call("XcBlockCrypt", {kDes, results + n++ * 8, block, table, kEncrypt});
    }
    CHECK(same(hex(c, results, 8), "95a8d72813daa94d"));
    CHECK(same(digest_of(c, results, 56 * 8), "f324fff5370f8dc73d23069730806b54de0bebb2"));
}

TEST_CASE(blocks_of_the_console) {
    Console c;
    const uint32_t key = keys(c), one = table_of(c, kDes, key), three = table_of(c, kDes3, key), text = c.memory(8), out = c.memory(8), back = c.memory(8);
    std::memcpy(c.k.ptr<char>(text), "Test", 4);
    const auto crypt = [&](uint32_t cipher, uint32_t to, uint32_t from, uint32_t operation) {
        c.call("XcBlockCrypt", {cipher, to, from, cipher ? three : one, operation});
        return digest_of(c, to, 8);
    };
    CHECK(same(crypt(kDes, out, text, kEncrypt), "2a6c52952c9423e788307285d4ca40e456e8b860"));
    CHECK(same(crypt(kDes, back, out, kDecrypt), "403458a226ff6b3ea649dec234057adf5857384a"));
    CHECK(std::memcmp(c.k.ptr<char>(back), "Test\0\0\0\0", 8) == 0);
    CHECK(same(crypt(kDes, out, text, kNeither), "2a6c52952c9423e788307285d4ca40e456e8b860"));                   // DES encrypts then,
    CHECK(same(crypt(kDes3, out, text, kNeither), "da5d184fd10f2e33a1d129fe8b29c27a48813ca2"));                  // triple DES decrypts
    CHECK(same(crypt(kDes3, out, text, kEncrypt), "39fd7abf54d25930bd76f1e375e0b495ea493360"));
    CHECK(same(crypt(kDes3, back, out, kDecrypt), "403458a226ff6b3ea649dec234057adf5857384a"));
    CHECK(same(crypt(0xFFFFFFFF, out, text, kEncrypt), "39fd7abf54d25930bd76f1e375e0b495ea493360"));             // no cipher of that number: triple DES
}

TEST_CASE(chains) {
    Console c;
    const uint32_t key = keys(c), one = table_of(c, kDes, key), three = table_of(c, kDes3, key), text = c.memory(40), out = c.memory(48), back = c.memory(40), chain = c.memory(8);
    std::memcpy(c.k.ptr<char>(text), "Secret string", 13);
    const auto crypt = [&](uint32_t cipher, uint32_t bytes, uint32_t to, uint32_t from, uint32_t operation) {
        std::memset(c.k.ptr<char>(chain), 0xCC, 8);
        c.call("XcBlockCryptCBC", {cipher, bytes, to, from, cipher ? three : one, operation, chain});
        return digest_of(c, to, 40);
    };
    // All of these are the console's.
    static constexpr char kPlain[] = "8f116dc76af3b128a2ca830f1e1fe3c84ae1e3ce";
    CHECK(same(crypt(kDes, 40, out, text, kEncrypt), "70d906b78889ca0a1f10a7ccc05ff3fda3d09e79"));
    CHECK(std::memcmp(c.k.ptr<char>(chain), c.k.ptr<char>(out + 32), 8) == 0);          // the last block, for the next call
    CHECK(same(crypt(kDes, 40, back, out, kDecrypt), kPlain));
    CHECK(std::memcmp(c.k.ptr<char>(chain), c.k.ptr<char>(out + 32), 8) == 0);
    CHECK(same(crypt(kDes, 40, back, text, kNeither), "1f28fc6217c246a5108cf1d8c57af62430f648f5"));              // decrypts here
    CHECK(same(crypt(kDes, 40, back, text, kDecrypt), "1f28fc6217c246a5108cf1d8c57af62430f648f5"));
    CHECK(same(crypt(kDes3, 40, out, text, kEncrypt), "3134e5a65f3b96ef0e76e7eaf4d34e19f9c11a1d"));
    CHECK(same(crypt(kDes3, 40, back, out, kDecrypt), kPlain));
    CHECK(same(crypt(kDes3, 40, back, text, kNeither), "42e598c066931e81d0c4e247007a0c1f6b7a16bb"));
    CHECK(same(crypt(kDes3, 40, back, text, kDecrypt), "42e598c066931e81d0c4e247007a0c1f6b7a16bb"));
    std::memset(c.k.ptr<char>(out), 0, 48);
    CHECK(same(crypt(kDes3, 11, out, text, kEncrypt), "4e9c6df9ccaca8fe33ba6a30b417090a9b3b8259"));              // 11 bytes are two blocks

    // In place, and in two calls that go on from each other.
    CHECK(same(crypt(kDes3, 40, out, text, kEncrypt), "3134e5a65f3b96ef0e76e7eaf4d34e19f9c11a1d"));
    std::memset(c.k.ptr<char>(chain), 0xCC, 8);
    c.call("XcBlockCryptCBC", {kDes3, 16, out, out, three, kDecrypt, chain});
    c.call("XcBlockCryptCBC", {kDes3, 24, out + 16, out + 16, three, kDecrypt, chain});
    CHECK(same(digest_of(c, out, 40), kPlain));
    const uint32_t before = c.word(chain);
    c.call("XcBlockCryptCBC", {kDes3, 0, out, out, three, kEncrypt, chain});            // nothing
    CHECK(same(digest_of(c, out, 40), kPlain));
    CHECK_EQ(c.word(chain), before);
}

TEST_MAIN_BEGIN
    RUN(keys_and_tables);
    RUN(published_blocks);
    RUN(known_answers);
    RUN(blocks_of_the_console);
    RUN(chains);
TEST_MAIN_END
