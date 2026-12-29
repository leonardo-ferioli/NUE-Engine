// Frames that come: the ring of pages, who they are for, when the console hears of them.
#include "bench.hpp"
#include "broadband/filter.hpp"
#include "nue_test.h"

#include <string_view>

using namespace bench;

namespace {
constexpr uint8_t kEverybody[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// What a driver does with the frame at RRP: its descriptor, then its bytes, over the end of the ring if need be. The page is not given back.
Bytes look_at_ring(exi::Driver& d, uint32_t& next, uint32_t& status) {
    const uint32_t page = d.chip(0x18, 2), word = d.chip(page * 256, 4), length = word >> 12 & 0xFFF;
    next = word & 0xFFF;
    status = word >> 24;
    const uint32_t from = page * 256 + 4, end = (d.chip(0x1A, 2) + 1) * 256;
    if (from + length <= end) return d.read(from, length);
    Bytes b = d.read(from, end - from);
    const Bytes rest = d.read(d.chip(0x0A, 2) * 256, length - (end - from));
    b.insert(b.end(), rest.begin(), rest.end());
    return b;
}
bool is(const Bytes& got, const Bytes& frame) {              // with its checksum after it, and filled up before that
    Bytes whole = frame;
    if (whole.size() < 60) whole.resize(60);
    const uint32_t crc = bba::crc32(whole);
    for (uint32_t i = 0; i < 4; ++i) whole.push_back(uint8_t(crc >> 8 * i));
    return got == whole;
}
}  // namespace

TEST_CASE(checksum) {
    const std::string_view digits = "123456789";
    const Bytes b(digits.begin(), digits.end());
    CHECK_EQ(bba::crc32(b), 0xCBF43926u);
    CHECK_EQ(bba::crc32(std::span<const uint8_t>(b).subspan(4), bba::crc32(std::span<const uint8_t>(b).first(4))), 0xCBF43926u);
}

TEST_CASE(one) {
    Bench b;
    b.begin();
    b.cable.coming.push_back(frame(kMac, 100));
    b.adapter.look();
    b.microseconds(5);
    CHECK_EQ(b.driver.chip(0x16, 2), 1u);                    // still on the cable
    b.microseconds(10);
    CHECK_EQ(b.driver.chip(0x16, 2), 2u);
    CHECK(b.cable.coming.empty());
    CHECK_EQ(b.driver.chip(0x09), 0x02u);
    CHECK(b.adapter.interrupt());
    uint32_t next = 0, status = 1;
    CHECK(is(look_at_ring(b.driver, next, status), frame(kMac, 100)));
    CHECK_EQ(next, 2u);
    CHECK_EQ(status, 0u);
    b.driver.chip_write(0x18, next, 2);
    b.driver.chip_write(0x09, 0x02);
    CHECK(!b.adapter.interrupt());

    b.come(frame(kEverybody, 42));                           // filled up to 60
    CHECK(is(look_at_ring(b.driver, next, status), frame(kEverybody, 42)));
    CHECK_EQ(status, 0x20u);
    CHECK_EQ(b.driver.chip(0x05), 0x20u);
    CHECK_EQ(b.driver.chip(0x200, 4) >> 12 & 0xFFF, 64u);
}

// Many frames of many lengths through a small ring, over its end again and again.
TEST_CASE(ring) {
    Bench b;
    b.begin(8);
    uint32_t wrapped = 0;
    for (uint32_t i = 0; i < 60; ++i) {
        const Bytes f = frame(kMac, 60 + i * 23 % 1455, uint8_t(i));
        b.come(f);
        const uint32_t page = b.driver.chip(0x18, 2);
        uint32_t next = 0, status = 0;
        CHECK(is(look_at_ring(b.driver, next, status), f));
        CHECK(next >= 1 && next <= 8);
        CHECK_EQ(next, b.driver.chip(0x16, 2));
        wrapped += next < page;
        b.driver.chip_write(0x18, next, 2);
        b.driver.chip_write(0x09, 0xFF);
    }
    CHECK(wrapped > 10);
}

TEST_CASE(full) {
    Bench b;
    b.begin(4);                                              // four pages, of which one stays free
    for (uint8_t i = 0; i < 5; ++i) b.come(frame(kMac, 200, i));
    b.microseconds(5000);
    CHECK_EQ(b.cable.coming.size(), size_t(2));              // they wait on the cable: nothing is lost
    CHECK_EQ(b.driver.chip(0x06, 2), 0u);
    for (uint8_t i = 0; i < 5; ++i) {
        uint32_t next = 0, status = 0;
        CHECK(is(look_at_ring(b.driver, next, status), frame(kMac, 200, i)));
        b.driver.chip_write(0x18, next, 2);
        b.microseconds(100);
    }
    CHECK(b.cable.coming.empty());

    b.come(frame(kMac, 1000));                               // it never will fit
    CHECK(b.cable.coming.empty());
    CHECK_EQ(b.driver.chip(0x06, 2), 1u);
    CHECK(b.driver.chip(0x09) & 0x80);
    CHECK_EQ(b.driver.chip(0x16, 2), b.driver.chip(0x18, 2));
}

TEST_CASE(for_whom) {
    const uint8_t other[6] = {0, 9, 0xBF, 0x11, 0x22, 0x34};
    const uint8_t group[6] = {1, 0, 0x5E, 0, 0, 1}, far_group[6] = {1, 0, 0x5E, 0x7F, 0xFF, 0xFA};
    const auto heard = [](uint32_t control, const uint8_t (&to)[6], const Bytes& groups = Bytes(8)) {
        Bench b;
        b.begin();
        b.driver.chip_write(0x01, control);
        b.driver.write(0x26, groups);
        b.come(frame(to, 64));
        CHECK(b.cable.coming.empty());
        return b.driver.chip(0x16, 2) == 2u;
    };
    CHECK(heard(0x00, kMac));
    CHECK(!heard(0x00, other));
    CHECK(heard(0x01, other));
    CHECK(!heard(0x00, kEverybody));
    CHECK(heard(0x10, kEverybody));
    CHECK(!heard(0x10, group));
    CHECK(heard(0x04, group));
    CHECK(heard(0x00, group, {0, 0, 0, 0x80, 0, 0, 0, 0}));  // bit 31 is that of this group, and 43 that of the other: worked out outside this program
    CHECK(!heard(0x00, far_group, {0, 0, 0, 0x80, 0, 0, 0, 0}));
    CHECK(heard(0x00, far_group, {0, 0, 0, 0, 0, 0x08, 0, 0}));
}

TEST_CASE(deaf) {
    Bench b;
    b.begin();
    b.driver.chip_write(0x00, 0);
    b.come(frame(kMac, 64));
    CHECK_EQ(b.cable.coming.size(), size_t(1));
    b.driver.chip_write(0x00, 8);
    b.microseconds(100);
    CHECK(b.cable.coming.empty());
}

TEST_CASE(together) {                                        // one interrupt for four frames, or for fewer when no more come
    Bench b;
    b.begin();
    b.driver.chip_write(0x01, 0x90);
    b.driver.chip_write(0x14, 25000, 2);                     // of 40 ns: 1 ms
    for (int i = 0; i < 3; ++i) b.come(frame(kMac, 64));
    CHECK(!b.adapter.interrupt());
    b.come(frame(kMac, 64));
    CHECK(b.adapter.interrupt());
    b.driver.chip_write(0x09, 2);
    b.come(frame(kMac, 64));
    CHECK(!b.adapter.interrupt());
    b.microseconds(700);
    CHECK(!b.adapter.interrupt());
    b.microseconds(300);
    CHECK(b.adapter.interrupt());
}

TEST_MAIN_BEGIN
RUN(checksum);
RUN(one);
RUN(ring);
RUN(full);
RUN(for_whom);
RUN(deaf);
RUN(together);
TEST_MAIN_END
