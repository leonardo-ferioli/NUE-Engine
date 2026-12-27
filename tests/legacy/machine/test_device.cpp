// Devices in the address space, transfers in blocks, values of either byte order, and the bus that tests of devices use.
#include "machine/support/test_bus.hpp"
#include "nue_test.h"

using namespace nue::legacy::machine;

namespace {
class Recorder final : public Device {
public:
    std::vector<uint64_t> written;
    uint64_t read(uint32_t address, unsigned bytes) override { return uint64_t(address) << 4 | bytes; }
    void write(uint32_t address, uint64_t value, unsigned bytes) override { written.push_back(uint64_t(address) << 40 | value << 4 | bytes); }
};
}  // namespace

TEST_CASE(the_last_range_wins) {
    DeviceMap map;
    Recorder a, b;
    map.add(0x1000, 0x100, a, "a");
    map.add(0x1040, 0x10, b, "b");
    CHECK(map.find(0x1000) == &a);
    CHECK(map.find(0x1048) == &b);
    CHECK_STR(map.name_of(0x1048), "b");
    CHECK(map.find(0x1100) == nullptr);
    unsigned nobody = 0;
    map.unclaimed = [&](uint32_t, uint64_t, unsigned, bool) { ++nobody; };
    map.open_bus = 0xFF;
    CHECK_EQ(map.read(0x2000, 1), uint64_t(0xFF));
    map.write(0x2000, 1, 1);
    CHECK_EQ(nobody, 2u);
    map.remove(b);
    CHECK(map.find(0x1048) == &a);
}

TEST_CASE(blocks_are_accesses_unless_the_device_takes_them) {
    Recorder r;
    const uint8_t bytes[6] = {1, 2, 3, 4, 5, 6};
    r.write_block(0x10, bytes, 6, true);
    CHECK_EQ(r.written.size(), size_t(3));
    CHECK_EQ(r.written[0], uint64_t(0x10) << 40 | uint64_t(0x01020304) << 4 | 4);
    CHECK_EQ(r.written[2], uint64_t(0x15) << 40 | uint64_t(6) << 4 | 1);
    r.written.clear();
    r.write_block(0x10, bytes, 4, false);
    CHECK_EQ(r.written[0], uint64_t(0x10) << 40 | uint64_t(0x04030201) << 4 | 4);
    uint8_t out[4];
    r.read_block(0x20, out, 4, true);
    CHECK_EQ(load_be<uint32_t>(out), 0x204u);
}

TEST_CASE(transfers_through_the_bus) {
    // A DMA controller knows an address and nothing of who is there.
    test::TestBus bus(0x100, 0x6000, true);
    Recorder r;
    bus.devices.add(0x8000, 0x100, r, "r");
    const uint8_t bytes[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    bus.write_block(0x6010, bytes, 8);
    CHECK_EQ(int(bus.bytes()[0x17]), 8);
    bus.write_block(0x8020, bytes, 8);
    CHECK_EQ(r.written.size(), size_t(2));
    CHECK_EQ(r.written[1], uint64_t(0x8024) << 40 | uint64_t(0x05060708) << 4 | 4);
    uint8_t back[8] = {};
    bus.read_block(0x6010, back, 8);
    CHECK_EQ(int(back[7]), 8);
    // Nobody is there: one word about it, and open bus.
    unsigned nobody = 0;
    DeviceMap map;
    map.open_bus = 0xFF;
    map.unclaimed = [&](uint32_t, uint64_t, unsigned count, bool) { nobody += count; };
    map.write_block(0x9000, bytes, 8, true);
    map.read_block(0x9000, back, 8, true);
    CHECK_EQ(nobody, 16u);
    CHECK_EQ(int(back[0]), 0xFF);
    // A bus that says nothing about transfers makes them of single accesses.
    struct Plain final : Bus {
        Clock clock_;
        std::vector<uint32_t> order;
        void raise(unsigned) override {}
        Clock& clock() override { return clock_; }
        uint64_t read(uint32_t address, unsigned) override { return address & 0xFF; }
        void write(uint32_t address, uint64_t, unsigned) override { order.push_back(address); }
    } plain;
    plain.write_block(0x40, bytes, 3);
    CHECK_EQ(plain.order.size(), size_t(3));
    CHECK_EQ(plain.order[2], 0x42u);
    plain.read_block(0x10, back, 2);
    CHECK_EQ(int(back[1]), 0x11);
}

TEST_CASE(byte_order) {
    struct Both { be<uint16_t> a; le<uint16_t> b; be<uint32_t> c; };
    static_assert(sizeof(Both) == 8 && alignof(Both) == 4);
    Both v;
    v.a = 0x1234;
    v.b = 0x1234;
    v.c = 0x01020304;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    CHECK(p[0] == 0x12 && p[1] == 0x34 && p[2] == 0x34 && p[3] == 0x12 && p[4] == 1 && p[7] == 4);
    CHECK_EQ(uint32_t(v.c), 0x01020304u);
}

TEST_CASE(the_bus_of_a_test) {
    test::TestBus bus(0x100, 0x6000, true);
    bus.write(0x6010, 0xAABBCCDD, 4);
    CHECK_EQ(int(bus.bytes()[0x10]), 0xAA);
    CHECK_EQ(bus.read(0x6012, 2), uint64_t(0xCCDD));
    CHECK(bus.memory(0x60F0, 0x10) != nullptr);
    CHECK(bus.memory(0x60F0, 0x11) == nullptr);
    CHECK(bus.memory(0x5FFF, 1) == nullptr);
    Recorder r;
    bus.devices.add(0x6000, 8, r, "r");
    CHECK_EQ(bus.read(0x6004, 1), uint64_t(0x60041));
    unsigned ticks = 0;
    Event tick([&](uint64_t when) { ++ticks; bus.raise(3); if (ticks < 5) bus.clock().at(tick, when + 10); });
    bus.clock().at(tick, 10);
    bus.advance(35);
    CHECK_EQ(bus.now(), uint64_t(35));
    CHECK_EQ(bus.count(3), 3u);
    CHECK(bus.lines.count(3) == 1);
    bus.lower(3);
    CHECK(bus.lines.empty());
    bus.advance(100);
    CHECK_EQ(ticks, 5u);
}

TEST_MAIN_BEGIN
RUN(the_last_range_wins);
RUN(blocks_are_accesses_unless_the_device_takes_them);
RUN(transfers_through_the_bus);
RUN(byte_order);
RUN(the_bus_of_a_test);
TEST_MAIN_END
