// XcUpdateCrypto: a title that puts functions of its own in the places of the kernel's.
#include "test_core.hpp"

using namespace core_test;

static constexpr const char* kPlaces[] = {
    "XcSHAInit", "XcSHAUpdate", "XcSHAFinal", "XcRC4Key", "XcRC4Crypt", "XcHMAC", "XcPKEncPublic", "XcPKDecPrivate", "XcPKGetKeyLen", "XcVerifyPKCS1Signature", "XcModExp",
    "XcDESKeyParity", "XcKeyTable", "XcBlockCrypt", "XcBlockCryptCBC", "XcCryptService",
};
static constexpr uint32_t kCount = sizeof kPlaces / sizeof *kPlaces, kKeyLength = 8, kParity = 11, kService = 15;

static uint32_t t_original, t_calls;

static uint32_t key_length(X86Context& ctx, uint32_t key) {
    ++t_calls;
    return 1000 + x86::call_guest(ctx, t_original, {key});                              // the one it stands for
}
static void parity(X86Context&, uint32_t key, uint32_t bytes) { std::memset(t_console->k.ptr<char>(key), '!', bytes); }
static uint32_t service(X86Context&, uint32_t operation, uint32_t arguments) { return operation * 100 + arguments; }

TEST_CASE(replaces) {
    Running c;
    t_calls = 0;
    const uint32_t key = c.memory(20), bytes = c.memory(4), table = c.memory(64), rom = c.memory(68);
    c.word(key + 4) = 72;
    c.word(rom + 64) = 0x23232323;
    CHECK_EQ(c.call("XcCryptService", {3, 4}), 0u);         // console: there is nothing in this place
    CHECK_EQ(c.call("XcPKGetKeyLen", {key}), 72u);

    c.call("XcUpdateCrypto", {0, rom});                     // only to ask
    for (uint32_t n = 0; n < kCount; ++n) {
        CHECK(c.word(rom + n * 4) != 0);
        for (uint32_t other = 0; other < n; ++other) CHECK(c.word(rom + n * 4) != c.word(rom + other * 4));
    }
    CHECK_EQ(c.word(rom + 64), 0x23232323u);
    t_original = c.word(rom + kKeyLength * 4);
    CHECK_EQ(x86::call_guest(c.ctx, t_original, {key}), 72u);

    c.word(table + kKeyLength * 4) = c.routine<&key_length>();
    c.word(table + kService * 4) = c.routine<&service>();
    c.call("XcUpdateCrypto", {table, 0});
    CHECK(c.call("XcPKGetKeyLen", {key}) == 1072 && t_calls == 1);
    CHECK_EQ(c.call("XcCryptService", {3, 4}), 304u);
    c.call("XcDESKeyParity", {bytes, 4});
    CHECK_EQ(c.word(bytes), 0x01010101u);                   // an empty place changes nothing

    std::memset(c.k.ptr<char>(table), 0, 64);
    c.word(table + kParity * 4) = c.routine<&parity>();
    std::memset(c.k.ptr<char>(rom), 0, 64);
    c.call("XcUpdateCrypto", {table, rom});                 // the one from before stays, and what is told is the kernel's own again
    c.call("XcDESKeyParity", {bytes, 4});
    CHECK_EQ(c.word(bytes), 0x21212121u);
    CHECK_EQ(c.call("XcPKGetKeyLen", {key}), 1072u);
    CHECK_EQ(c.word(rom + kKeyLength * 4), t_original);
}

// Each place of the table is the function of that name: with each of them replaced alone, exactly that one is another.
static uint32_t t_answered;
static uint32_t one(X86Context&, uint32_t) { return ++t_answered; }
static uint32_t two(X86Context&, uint32_t, uint32_t) { return ++t_answered; }
static uint32_t three(X86Context&, uint32_t, uint32_t, uint32_t) { return ++t_answered; }
static uint32_t five(X86Context&, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return ++t_answered; }
static uint32_t seven(X86Context&, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return ++t_answered; }
TEST_CASE(order) {
    Running c;
    const uint32_t routines[8] = {0, c.routine<&one>(), c.routine<&two>(), c.routine<&three>(), 0, c.routine<&five>(), 0, c.routine<&seven>()};
    const uint32_t table = c.memory(64);
    for (uint32_t n = 0; n < kCount; ++n) {
        const uint32_t words = loader::find_export(loader::ordinal_of(kPlaces[n]))->argument_bytes / 4u;
        CHECK(words < 8 && routines[words] != 0);
        std::memset(c.k.ptr<char>(table), 0, 64);
        c.word(table + n * 4) = routines[words];
        c.call("XcUpdateCrypto", {table, 0});
        const uint32_t before = t_answered;
        switch (words) {
        case 1: c.call(kPlaces[n], {0}); break;
        case 2: c.call(kPlaces[n], {0, 0}); break;
        case 3: c.call(kPlaces[n], {0, 0, 0}); break;
        case 5: c.call(kPlaces[n], {0, 0, 0, 0, 0}); break;
        case 7: c.call(kPlaces[n], {0, 0, 0, 0, 0, 0, 0}); break;
        }
        CHECK_EQ(t_answered, before + 1);
    }
}

TEST_MAIN_BEGIN
    RUN(replaces);
    RUN(order);
TEST_MAIN_END
