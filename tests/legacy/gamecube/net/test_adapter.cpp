// Who the adapter says it is, the question it asks its driver, and the chip's registers as a driver finds them.
#include "bench.hpp"
#include "nue_test.h"
#include "third_party/libogc/challenge.hpp"

using namespace bench;

namespace {
enum : uint32_t { kMask = 2, kStatus = 3, kDevice = 4, kStart = 5, kChallenge = 8, kResponse = 9, kResult = 11, kReset = 15 };
}  // namespace

TEST_CASE(identity) {
    Bench b;
    CHECK_EQ(b.driver.adapter(0, 4), 0x04020200u);
    CHECK_EQ(b.driver.adapter(1), 0xF0u);
    CHECK_EQ(b.driver.adapter(0, 6), 0x02000000u);           // nothing after the fourth byte
    b.driver.adapter_write(kDevice, 0x1234, 2);
    CHECK_EQ(b.driver.adapter(kDevice, 2), 0x1234u);
    b.driver.adapter_write(kMask, 0xF8);
    CHECK_EQ(b.driver.adapter(kMask), 0xF8u);
    b.driver.adapter(kReset);
    CHECK_EQ(b.driver.adapter(kMask), 0u);
    CHECK_EQ(b.driver.adapter(0x33), 0u);                    // nobody knows it, and the log says so
}

// Numbers worked out from the driver's formula outside this program.
TEST_CASE(formula) {
    CHECK_EQ(bba::challenge_answer(0x00000000, 0xF0, 0xD107), 0x9847989Eu);
    CHECK_EQ(bba::challenge_answer(0xFFFFFFFF, 0xF0, 0xD107), 0xD79B489Eu);
    CHECK_EQ(bba::challenge_answer(0x12345678, 0xF0, 0xD107), 0xAEE57804u);
    CHECK_EQ(bba::challenge_answer(0xDEADBEEF, 0xF0, 0xD107), 0xA145DFD1u);
    CHECK_EQ(bba::challenge_answer(0x12345678, 0x05, 0xD107), 0x83CE0204u);
    CHECK_EQ(bba::challenge_answer(0xDEADBEEF, 0xF0, 0x1234), 0xA1451AC4u);
}

TEST_CASE(challenge) {
    Bench b;
    b.driver.adapter(kReset);
    b.driver.adapter_write(kDevice, 0xD107, 2);
    b.driver.adapter_write(kMask, 0xF8);
    b.driver.adapter_write(kResponse, 0x12345678, 4);        // nobody asked yet
    CHECK_EQ(b.driver.adapter(kStatus), 0u);
    b.driver.adapter_write(kStart, 0x4E);
    CHECK(!b.adapter.interrupt());
    b.microseconds(2000);
    CHECK(b.adapter.interrupt());
    CHECK_EQ(b.changes, 1);
    CHECK_EQ(b.driver.adapter(kStatus), 0x10u);
    b.driver.adapter_write(kStatus, 0x10);
    CHECK(!b.adapter.interrupt());

    const uint32_t question = b.driver.adapter(kChallenge, 4);
    b.driver.adapter_write(kResponse, bba::challenge_answer(question, uint8_t(b.driver.adapter(1)), 0xD107), 4);
    CHECK(b.adapter.interrupt());
    CHECK_EQ(b.driver.adapter(kStatus), 0x08u);
    CHECK_EQ(b.driver.adapter(kResult), 1u);
    b.driver.adapter_write(kStatus, 0x08);
    b.driver.adapter_write(kStart, 0x4E);                    // the driver does this again when it is asked. It is asked once
    b.microseconds(5000);
    CHECK_EQ(b.driver.adapter(kStatus), 0u);

    b.driver.adapter(kReset);
    b.driver.adapter_write(kStart, 0x4E);
    b.microseconds(2000);
    CHECK(!b.adapter.interrupt());                           // the mask is empty
    CHECK_EQ(b.driver.adapter(kStatus), 0x10u);
    CHECK(b.driver.adapter(kChallenge, 4) != question);
    b.driver.adapter_write(kResponse, 0, 4);
    CHECK_EQ(b.driver.adapter(kResult), 2u);
}

TEST_CASE(registers) {
    Bench b;
    exi::Driver& d = b.driver;
    CHECK(d.read(0x20, 6) == Bytes(kMac, kMac + 6));
    CHECK_EQ(d.chip(0x00), 0u);
    CHECK_EQ(d.chip(0x01), 1u);
    CHECK_EQ(d.chip(0x30), 0x84u | 0x28u);                   // the link: agreed, good
    CHECK_EQ(d.chip(0x31) & 0x1C, 0x1Cu);
    CHECK_EQ(d.chip(0x44, 4), 0x00014D58u);                  // "XM", 1
    const uint32_t ours = d.chip(0x5E), theirs = d.chip(0x5F);
    CHECK((ours | theirs) & 0x10 && !((theirs & ~ours) & 0x0F));                 // what a driver looks at before it lets both sides agree anew

    d.chip_write(0x0A, 0x0F01, 2);                           // of 16 bits, the lowest byte first, one after the other
    CHECK(d.read(0x0A, 2) == (Bytes{0x01, 0x0F}));
    d.write(0x26, {1, 2, 3, 4, 5, 6, 7, 8});
    CHECK(d.read(0x26, 8) == (Bytes{1, 2, 3, 4, 5, 6, 7, 8}));
    d.write(0x20, {9, 9, 9, 9, 9, 9});
    d.chip_write(0x1C, 0x20);                                // the address again as it is written into the adapter
    CHECK(d.read(0x20, 6) == Bytes(kMac, kMac + 6));
    d.chip_write(0x44, 0);
    CHECK_EQ(d.chip(0x44), 0x58u);

    // Two registers of the driver's interrupt handler: a bit goes when it is written.
    d.chip_write(0x01, 0x10);
    d.chip_write(0x08, 0x06);
    CHECK_EQ(d.chip(0x08), 6u);
}

// The packet memory begins after the registers, and its first page shows only behind the end.
TEST_CASE(memory) {
    Bench b;
    exi::Driver& d = b.driver;
    Bytes page;
    for (uint32_t i = 0; i < 300; ++i) page.push_back(uint8_t(i * 7));
    d.write(0x0F80, page);
    CHECK(d.read(0x0F80, 300) == page);
    CHECK(d.read(0x1000, 172) == Bytes(page.begin() + 128, page.end()));
    CHECK(d.read(0x2100 + 0xE80, 128) == Bytes(page.begin(), page.begin() + 128));
    CHECK_EQ(d.chip(0x2001), 1u);                            // and then the registers again

    // Three ports: written at TWP, read at IORDP and RRP, a page after the other.
    d.chip_write(0x0A, 9, 2);
    d.chip_write(0x0C, 2, 2);
    d.chip_write(0x1A, 9, 2);
    d.chip_write(0x0E, 8, 2);
    d.write(0x34, page);
    CHECK(d.read(0x800, 256) == Bytes(page.begin(), page.begin() + 256));
    CHECK(d.read(0x200, 44) == Bytes(page.begin() + 256, page.end()));           // the pages to send from end before those of the ring
    CHECK_EQ(d.chip(0x0E, 2), 2u);
    d.chip_write(0x1E, 8, 2);
    CHECK(d.read(0x4C, 256) == Bytes(page.begin(), page.begin() + 256));
    CHECK_EQ(d.chip(0x1E, 2), 9u);
    d.chip_write(0x18, 8, 2);
    CHECK_EQ(d.chip(0x40, 4), 0x150E0700u);
    CHECK_EQ(d.chip(0x40, 4), 0x312A231Cu);
}

TEST_CASE(reset) {
    Bench b;
    b.begin();
    b.come(frame(kMac, 100));
    CHECK(b.adapter.interrupt());
    CHECK_EQ(b.cable.resets, 1);
    b.driver.chip_write(0x00, 1);
    CHECK_EQ(b.driver.chip(0x00), 1u);
    CHECK(!b.adapter.interrupt());
    b.driver.chip_write(0x00, 0);
    CHECK_EQ(b.driver.chip(0x00), 0u);
    CHECK_EQ(b.driver.chip(0x01), 1u);
    CHECK_EQ(b.driver.chip(0x09), 0u);
    CHECK_EQ(b.driver.chip(0x08), 0xFFu);                    // the mask, the pages and the address are not touched
    CHECK_EQ(b.driver.chip(0x16, 2), 2u);
    CHECK(b.driver.read(0x20, 6) == Bytes(kMac, kMac + 6));
    CHECK_EQ(b.cable.resets, 2);
}

TEST_MAIN_BEGIN
RUN(identity);
RUN(formula);
RUN(challenge);
RUN(registers);
RUN(memory);
RUN(reset);
TEST_MAIN_END
