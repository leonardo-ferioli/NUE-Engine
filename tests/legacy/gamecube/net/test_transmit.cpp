// Frames that the console sends: through the FIFO, from the packet memory, back to itself.
#include "bench.hpp"
#include "nue_test.h"

using namespace bench;

namespace {
constexpr uint8_t kOther[6] = {2, 1, 1, 1, 1, 1};
}  // namespace

TEST_CASE(fifo) {
    Bench b;
    b.begin();
    const Bytes f = frame(kOther, 1000);
    b.driver.write(0x48, f);
    CHECK_EQ(b.driver.chip(0x3E, 2), 1000u);
    b.driver.chip_write(0x00, 0x0C);
    CHECK_EQ(b.driver.chip(0x00), 0x0Cu);                    // it takes its time on the cable: 82 us with what goes around it
    CHECK(b.cable.sent.empty());
    b.microseconds(70);
    CHECK(b.cable.sent.empty() && !b.adapter.interrupt());
    b.microseconds(20);
    CHECK_EQ(b.cable.sent.size(), size_t(1));
    CHECK(b.cable.sent.size() == 1 && b.cable.sent[0] == f);
    CHECK_EQ(b.driver.chip(0x00), 0x08u);
    CHECK_EQ(b.driver.chip(0x09), 0x04u);
    CHECK_EQ(b.driver.chip(0x04), 0u);
    CHECK_EQ(b.driver.chip(0x3E, 2), 0u);
    CHECK(b.adapter.interrupt());
    CHECK_EQ(b.driver.adapter(3), 0x80u);
    b.driver.chip_write(0x09, 0x04);
    CHECK(!b.adapter.interrupt());

    b.driver.write(0x48, frame(kOther, 60, 5));              // the next one
    b.driver.chip_write(0x00, 0x0C);
    b.microseconds(50);
    CHECK(b.cable.sent.size() == 2 && b.cable.sent[1] == frame(kOther, 60, 5));
}

TEST_CASE(count) {                                           // whole words into the FIFO, and the true length beside it
    Bench b;
    b.begin();
    Bytes f = frame(kOther, 61);
    const Bytes whole = f;
    f.resize(64);
    b.driver.write(0x48, f);
    b.driver.chip_write(0x32, 0x40);
    b.driver.chip_write(0x3E, 61, 2);
    b.driver.chip_write(0x00, 0x0C);
    b.microseconds(50);
    CHECK(b.cable.sent.size() == 1 && b.cable.sent[0] == whole);
}

TEST_CASE(too_long) {
    Bench b;
    b.begin();
    b.driver.write(0x48, frame(kOther, 1600));
    CHECK_EQ(b.driver.chip(0x09), 0x20u);
    b.driver.chip_write(0x00, 0x0C);
    b.microseconds(500);
    CHECK(b.cable.sent.empty());
    CHECK_EQ(b.driver.chip(0x09), 0x30u);
    CHECK(b.driver.chip(0x04) & 0x80);
    b.driver.write(0x48, frame(kOther, 1514));
    b.driver.chip_write(0x00, 0x0C);
    b.microseconds(500);
    CHECK(b.cable.sent.size() == 1 && b.cable.sent[0] == frame(kOther, 1514));
}

// Two frames in the packet memory, each behind a word that says where the next one is, how long it is and whose it is.
TEST_CASE(from_memory) {
    Bench b;
    b.begin();
    exi::Driver& d = b.driver;
    d.chip_write(0x0A, 6, 2);                                // receive from page 6 on; send from 1 to 5
    d.chip_write(0x0C, 1, 2);
    d.chip_write(0x12, 4, 2);
    const Bytes one = frame(kOther, 700, 1), two = frame(kOther, 80, 2);
    const auto put = [&](uint32_t page, uint32_t next, const Bytes& f) {
        const uint32_t word = next | uint32_t(f.size()) << 12 | 0x80000000u;
        Bytes whole = {uint8_t(word), uint8_t(word >> 8), uint8_t(word >> 16), uint8_t(word >> 24)};
        whole.insert(whole.end(), f.begin(), f.end());
        for (size_t i = 0; i < whole.size(); i += 256) {
            d.write(page * 256, Bytes(whole.begin() + std::ptrdiff_t(i), whole.begin() + std::ptrdiff_t(std::min(i + 256, whole.size()))));
            page = page == 5 ? 1 : page + 1;
        }
    };
    put(4, 2, one);                                          // pages 4, 5 and 1
    put(2, 2, two);
    d.chip_write(0x00, 0x0A);
    b.microseconds(500);
    CHECK_EQ(b.cable.sent.size(), size_t(2));
    CHECK(b.cable.sent.size() == 2 && b.cable.sent[0] == one && b.cable.sent[1] == two);
    CHECK_EQ(d.chip(0x00), 0x08u);
    CHECK_EQ(d.chip(0x09), 0x04u);
    CHECK_EQ(d.chip(0x403), 0u);                             // the guest's again
    CHECK_EQ(d.chip(0x203), 0u);
    CHECK_EQ(d.chip(0x12, 2), 2u);
    d.chip_write(0x00, 0x0A);                                // nothing there to send
    CHECK_EQ(d.chip(0x00), 0x08u);
}

TEST_CASE(loopback) {
    Bench b;
    b.begin();
    b.driver.write(0x48, frame(kMac, 100));
    b.driver.chip_write(0x00, 0x1C);
    b.microseconds(50);
    CHECK(b.cable.sent.empty());
    CHECK_EQ(b.driver.chip(0x09), 0x06u);
    CHECK_EQ(b.driver.chip(0x100, 4), 2u | 104u << 12);
    CHECK(b.driver.read(0x104, 100) == frame(kMac, 100));
}

TEST_MAIN_BEGIN
RUN(fifo);
RUN(count);
RUN(too_long);
RUN(from_memory);
RUN(loopback);
TEST_MAIN_END
