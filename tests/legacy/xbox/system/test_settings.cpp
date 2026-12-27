// The settings memory, each setting by its number.
#include "test_core.hpp"
#include "ex/settings.hpp"

#include <algorithm>
#include <array>

using namespace core_test;

struct Answer { uint32_t status, type, length; std::vector<uint8_t> bytes; };
static Answer ask(Console& c, uint32_t index, uint32_t room) {
    const uint32_t type = c.memory(8), result = type + 4, value = c.memory(room + 4);
    c.word(type) = c.word(result) = 0xCCCCCCCC;
    std::memset(&c.byte(value), 0xCC, room + 4);
    Answer a;
    a.status = c.call("ExQueryNonVolatileSetting", {index, type, value, room, result});
    a.type = c.word(type);
    a.length = c.word(result);
    a.bytes.assign(&c.byte(value), &c.byte(value) + room);
    CHECK_EQ(c.word(value + room), 0xCCCCCCCCu);            // no more than there is room for
    return a;
}
static uint32_t number(Console& c, uint32_t index) {
    const Answer a = ask(c, index, 4);
    CHECK(a.status == 0 && a.type == 4 && a.length == 4);
    uint32_t v;
    std::memcpy(&v, a.bytes.data(), 4);
    return v;
}
static uint32_t save(Console& c, uint32_t index, const std::vector<uint8_t>& bytes, uint32_t type = 3) {
    const uint32_t at = c.memory(uint32_t(bytes.size()) + 1);
    std::copy(bytes.begin(), bytes.end(), &c.byte(at));
    return c.call("ExSaveNonVolatileSetting", {index, type, at, uint32_t(bytes.size())});
}
static std::vector<uint8_t> word(uint32_t v) { return {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)}; }

static SystemConfig somebody() {
    SystemConfig config;
    config.language = 3;
    config.video = 0x00010000;
    config.audio = 0x00010002;
    config.av_region = 0x00800300;
    config.game_region = 4;
    config.time_zone_minutes = -60;
    config.ethernet_address = {1, 2, 3, 4, 5, 6};
    config.serial = "ABCDEFGHIJKLMNO";                      // longer than its place
    config.hard_disk_key.fill(9);
    return config;
}

TEST_CASE(numbers) {
    Console c(somebody());
    // By number, all of them: what a title gets on a console whose owner is SystemConfig.
    static constexpr uint32_t kExpected[19] = {uint32_t(-60), 0, 0, 0, 0, 0, 0, 3, 0x00010000, 0x00010002, 0, 0, 0, 0, 0, 0, 0, 0, 2};
    for (uint32_t index = 0; index < 19; ++index) {
        if (index != 1 && index != 4) { CHECK_EQ(number(c, index), kExpected[index]); continue; }
        const Answer name = ask(c, index, 4);               // of the time zone: four letters
        CHECK(name.status == 0 && name.type == 3 && name.length == 4);
    }
    CHECK_EQ(number(c, 0x103), 0x00800300u);
    CHECK_EQ(number(c, 0x104), 4u);
}

TEST_CASE(bytes) {
    Console c(somebody());
    const Answer serial = ask(c, 0x100, 12);
    CHECK(serial.status == 0 && serial.type == 3 && serial.length == 12 && std::memcmp(serial.bytes.data(), "ABCDEFGHIJKL", 12) == 0);
    // More room than needed: the rest is cleared.
    const Answer ethernet = ask(c, 0x101, 9);
    static constexpr uint8_t kAddress[9] = {1, 2, 3, 4, 5, 6, 0, 0, 0};
    CHECK(ethernet.status == 0 && ethernet.length == 6 && std::equal(std::begin(kAddress), std::end(kAddress), ethernet.bytes.begin()));
    CHECK(ask(c, 0x102, 16).status == 0);
    // Too little: only the length is told.
    const Answer little = ask(c, 0x101, 5);
    CHECK(little.status == uint32_t(kStatusBufferTooSmall) && little.length == 6 && little.type == 0xCCCCCCCC && little.bytes[0] == 0xCC);
    for (const uint32_t none : {0x13u, 0xFEu, 0x105u, 0x1FFu, 0x200u, 0xFFFDu}) {
        const Answer a = ask(c, none, 4);
        CHECK(a.status == uint32_t(kStatusObjectNameNotFound) && a.length == 0xCCCCCCCC);
    }
    // A title that does not want to know type and length says so.
    const uint32_t value = c.memory(4);
    CHECK_EQ(c.call("ExQueryNonVolatileSetting", {7, 0, value, 4, 0}), 0u);
    CHECK_EQ(c.word(value), 3u);
}

// The words of a block, its checksum included, add up to all ones with their carries.
static bool sealed(const std::vector<uint8_t>& block) {
    uint64_t sum = 0;
    for (size_t at = 0; at < block.size(); at += 4) { uint32_t v; std::memcpy(&v, &block[at], 4); sum += v; }
    while (sum >> 32) sum = (sum & 0xFFFFFFFF) + (sum >> 32);
    return sum == 0xFFFFFFFF;
}
TEST_CASE(blocks) {
    Console c(somebody());
    const Answer user = ask(c, 0xFF, 96), all = ask(c, 0xFFFF, 256), first = ask(c, 0xFFFE, 48);
    CHECK(user.status == 0 && user.length == 96 && all.status == 0 && all.length == 256 && first.status == 0 && first.length == 48);
    CHECK(sealed(user.bytes) && sealed({all.bytes.begin() + 48, all.bytes.begin() + 96}));
    CHECK(std::equal(user.bytes.begin(), user.bytes.end(), all.bytes.begin() + 96) && std::equal(first.bytes.begin(), first.bytes.end(), all.bytes.begin()));
    CHECK(all.bytes[96 + 48] == 3 && all.bytes[96 + 4] == uint8_t(-60) && all.bytes[48 + 4] == 'A' && all.bytes[48 + 16] == 1 && all.bytes[48 + 40 + 1] == 3);
    CHECK(all.bytes[28] == 9 && all.bytes[44] == 4 && all.bytes[20] == 0);      // not encrypted, and it says so

    // The owner's block as a whole
    std::vector<uint8_t> block = user.bytes;
    block[48] = 5;
    CHECK_EQ(save(c, 0xFF, block), 0u);
    CHECK_EQ(number(c, 7), 5u);
    CHECK(sealed(ask(c, 0xFF, 96).bytes));
}

TEST_CASE(saving) {
    Console c(somebody());
    CHECK_EQ(save(c, 7, word(6), 4), 0u);
    CHECK_EQ(number(c, 7), 6u);
    CHECK_EQ(number(c, 8), 0x00010000u);
    CHECK_EQ(save(c, 0x11, {0x34, 0x12}), 0u);              // shorter than its place: the rest is zeros
    CHECK_EQ(number(c, 0x11), 0x1234u);
    CHECK_EQ(save(c, 0x11, {1, 2, 3, 4, 5}), uint32_t(kStatusInvalidParameter));
    CHECK_EQ(number(c, 0x11), 0x1234u);
    // What the factory wrote stays, and so does the encrypted part.
    for (const uint32_t index : {0x100u, 0x101u, 0x102u, 0x103u, 0x104u, 0xFFFEu, 0x55u}) CHECK_EQ(save(c, index, word(1)), uint32_t(kStatusObjectNameNotFound));
    CHECK_EQ(number(c, 0x104), 4u);
    CHECK(sealed(ask(c, 0xFF, 96).bytes));
    // There is no hard disk in this test, which is said once.
    CHECK_EQ(std::count_if(c.log.begin(), c.log.end(), [](const std::string& s) { return s.find("cannot be written") != std::string::npos; }), 1);
}

// The chip itself, byte by byte over the bus: how programs without the SDK read it.
TEST_CASE(over_the_bus) {
    Console c(somebody());
    const uint32_t value = c.memory(4);
    CHECK_EQ(c.call("HalReadSMBusValue", {0xA9, 96 + 48, 0, value}), 0u);
    CHECK_EQ(c.word(value), 3u);
    CHECK_EQ(c.call("HalReadSMBusValue", {0xA8, 48 + 4, 1, value}), 0u);
    CHECK_EQ(c.word(value), uint32_t('A' | 'B' << 8));
    CHECK_EQ(c.call("HalWriteSMBusValue", {0xA8, 96 + 48, 0, 8}), 0u);
    CHECK_EQ(number(c, 7), 8u);
}

TEST_CASE(refurbished) {
    Console c;
    const uint32_t info = c.memory(sizeof(ex::RefurbInfo));
    const auto& r = *c.k.ptr<ex::RefurbInfo>(info);
    CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 16, 0}), 0u);
    CHECK(r.Signature == ex::kRefurbSignature && r.PowerCycles == 1 && r.FirstSwitchedOn == int64_t(c.k.system_time()));
    CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 16, 0}), 0u);
    CHECK_EQ(r.PowerCycles, 1u);
    c.word(info + 4) = 77;
    CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 16, 1}), 0u);
    c.word(info + 4) = 0;
    CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 16, 0}), 0u);
    CHECK_EQ(r.PowerCycles, 77u);
    c.word(info) = 1;                                       // without the signature it is nothing
    CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 16, 1}), 0u);
    CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 16, 0}), 0u);
    CHECK(r.Signature == 0 && r.PowerCycles == 0 && r.FirstSwitchedOn == 0);
    CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 12, 0}), uint32_t(kStatusInvalidParameter));
}

TEST_MAIN_BEGIN
    RUN(numbers);
    RUN(bytes);
    RUN(blocks);
    RUN(saving);
    RUN(over_the_bus);
    RUN(refurbished);
TEST_MAIN_END
