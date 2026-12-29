// The reader of bits against the writer of the tests, its ends, and the start codes.
#include "bit_writer.hpp"
#include "bits/bit_reader.hpp"
#include "bits/ratio.hpp"
#include "bits/start_codes.hpp"
#include "nue_test.h"

using namespace nue::legacy::host_video;

TEST_CASE(numbers_come_back) {
    Random random;
    for (int round = 0; round < 200; ++round) {
        Bits b;
        std::vector<std::pair<uint32_t, uint32_t>> wrote;       // kind (0 to 32: that many bits; 40 ue, 41 se), value
        for (int i = 0; i < 60; ++i) {
            const uint32_t kind = random(4) == 0 ? 40 + random(2) : random(33);
            const uint32_t raw = random(0xFFFFFFFF) >> random(32);
            const uint32_t value = kind < 32 ? raw & ((1u << kind) - 1) : raw;
            if (kind == 40) b.ue(value);
            else if (kind == 41) b.se(int32_t(value & 0x7FFFFFFF) * ((i & 1) ? 1 : -1));
            else b.u(kind, value);
            wrote.push_back({kind, value});
        }
        const Bytes plain = b.stop().written(), escaped = nal(0x65, plain);
        BitReader a(plain, Escapes::None), c(std::span(escaped).subspan(5), Escapes::H264);
        int i = 0;
        for (const auto& [kind, value] : wrote) {
            for (BitReader* r : {&a, &c}) {
                if (kind == 40) CHECK_EQ(r->ue(), value);
                else if (kind == 41) CHECK_EQ(r->se(), int32_t(value & 0x7FFFFFFF) * ((i & 1) ? 1 : -1));
                else CHECK_EQ(r->bits(kind), value);
            }
            ++i;
        }
        CHECK(a.flag() && c.flag() && a.ok() && c.ok());
    }
}

TEST_CASE(largest_codes) {
    Bits b;
    b.ue(0xFFFFFFFE).se(INT32_MAX).se(-INT32_MAX).ue(0);
    BitReader r(b.written(), Escapes::None);
    CHECK_EQ(r.ue(), 0xFFFFFFFEu);
    CHECK_EQ(r.se(), INT32_MAX);
    CHECK_EQ(r.se(), -INT32_MAX);
    CHECK_EQ(r.ue(), 0u);
    CHECK(r.ok());

    Bits longer;                                        // 32 zeros: more than any code has
    longer.u(32, 0).u(32, 0xFFFFFFFF).u(32, 0);
    BitReader too(longer.written(), Escapes::None);
    CHECK_EQ(too.ue(), 0u);
    CHECK(!too.ok());
}

TEST_CASE(the_end) {
    const Bytes three = {0xAB, 0xCD, 0xEF};
    BitReader r(three, Escapes::None);
    CHECK_EQ(r.bits(20), 0xABCDEu);
    CHECK_EQ(r.bits(5), 0u);                             // one bit too many: no part of a number
    CHECK(!r.ok());
    CHECK_EQ(r.bits(1), 0u);
    CHECK_EQ(r.ue(), 0u);
    CHECK_EQ(r.se(), 0);
    BitReader exact(three, Escapes::None);
    exact.skip(24);
    CHECK(exact.ok());
    exact.skip(1);
    CHECK(!exact.ok());
    BitReader most(three, Escapes::None);
    CHECK_EQ(most.ue_to(3), 0u);
    CHECK(most.ok());
    CHECK_EQ(most.ue_to(1), 1u);                         // 010 1011: 010 is 1
    BitReader above(three, Escapes::None);
    above.skip(1);
    CHECK_EQ(above.ue_to(0), 0u);
    CHECK(!above.ok());
    BitReader none({}, Escapes::H264);
    CHECK_EQ(none.bits(0), 0u);
    CHECK(none.ok());
    none.flag();
    CHECK(!none.ok());
}

TEST_CASE(escapes) {
    const Bytes stream = {0, 0, 3, 0, 0, 3, 1, 0, 3, 0, 0, 3};       // 0 0 | 0 0 | 1 0 3 0 0, and a last one that hides nothing
    BitReader r(stream, Escapes::H264);
    for (uint32_t expected : {0u, 0u, 0u, 0u, 1u, 0u, 3u, 0u, 0u}) CHECK_EQ(r.bits(8), expected);
    CHECK(r.ok());
    r.flag();
    CHECK(!r.ok());
}

TEST_CASE(start_codes) {
    const Bytes stream = {7, 0, 0, 0, 0, 1, 9, 5, 0, 0, 1, 0, 1, 0, 1, 0, 0, 2, 0, 0, 0, 1, 0xB7, 0, 0, 1, 8, 0, 0, 1};
    StartCodes codes(stream);
    Section s;
    CHECK(codes.next(s) && s.code == 9 && s.body.size() == 1 && s.body[0] == 5 && s.onwards.size() == stream.size() - 3);
    CHECK(codes.next(s) && s.code == 0 && s.body.size() == 7 && s.body[6] == 0);        // 1 0 1 0 0 2 and the zero before the next start code
    CHECK(codes.next(s) && s.code == 0xB7 && s.body.empty());
    CHECK(codes.next(s) && s.code == 8 && s.body.empty());
    CHECK(!codes.next(s));                              // 00 00 01 without its code
    CHECK(!codes.next(s));
    for (size_t length = 0; length < 4; ++length) {
        StartCodes nothing(std::span(stream).subspan(2, length));
        CHECK(!nothing.next(s));
    }

    // Every place a start code can have, against a search byte by byte.
    Random random;
    for (int round = 0; round < 2000; ++round) {
        Bytes noise(40);
        for (uint8_t& b : noise) b = uint8_t(random(3));
        StartCodes found(noise);
        for (size_t i = 0; i + 4 <= noise.size(); ++i) {
            if (noise[i] != 0 || noise[i + 1] != 0 || noise[i + 2] != 1) continue;
            CHECK(found.next(s));
            CHECK_EQ(noise.size() - s.onwards.size(), i);
            CHECK_EQ(s.code, noise[i + 3]);
            i += 3;
        }
        CHECK(!found.next(s));
    }
}

TEST_CASE(ratios) {
    uint32_t a = 9, b = 9;
    set_ratio(60000, 2002, a, b);
    CHECK(a == 30000 && b == 1001);
    set_ratio(0, 5, a, b);
    CHECK(a == 0 && b == 0);
    set_ratio(5, 0, a, b);
    CHECK(a == 0 && b == 0);
    set_ratio(1, uint64_t(0xFFFFFFFF) * 2, a, b);       // too small a number to be written
    CHECK(a == 0 && b == 0);
    set_ratio(0xFFFFFFFD, uint64_t(0xFFFFFFFF) * 2, a, b);
    CHECK_NEAR(double(a) / b, 0.5, 1e-8);
}

TEST_MAIN_BEGIN
RUN(numbers_come_back);
RUN(largest_codes);
RUN(the_end);
RUN(escapes);
RUN(start_codes);
RUN(ratios);
TEST_MAIN_END
