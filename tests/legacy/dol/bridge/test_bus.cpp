// The registers: which device gets an access, with which width; what the program sees at 0xC0000000 and above; the write-gather pipe.
#include "bus/bus_impl.hpp"
#include "machine/fakes.hpp"
#include "nue_legacy/dol/bridge/testing.hpp"
#include "nue_legacy/ppc/memory.h"
#include "nue_test.h"

#include <iterator>
#include <random>

using namespace nue::legacy;
using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {

struct Echo final : Device {                        // says who it is and where it was asked
    explicit Echo(uint32_t number) : name(number << 24) {}
    uint32_t read(uint32_t offset, uint32_t) override { return name | (offset & 0xFFFFFF); }
    void write(uint32_t offset, uint32_t value, uint32_t bytes) override { last = {offset, value, bytes}; }
    struct Write { uint32_t offset, value, bytes; };
    uint32_t name;
    Write last{};
};

TEST_CASE(whom_an_address_belongs_to) {
    bridge::BusImpl bus;
    Echo pi(1), fifo(2), vi(3), efb(4), far(5);
    bus.attach(0x0C003000, 0x100, pi);
    bus.attach(0x0C00300C, 0x0C, fifo);             // inside the first one, and smaller than a cell of the table
    bus.attach(0x0C002000, 0x100, vi);
    bus.attach(0x08000000, 64u << 20, efb);
    bus.attach(0x20000000, 0x10, far);              // outside the table
    CHECK_EQ(bus.read(0x0C003000, 4), 0x01000000u);
    CHECK_EQ(bus.read(0x0C003008, 4), 0x01000008u);
    CHECK_EQ(bus.read(0x0C00300C, 4), 0x02000000u);
    CHECK_EQ(bus.read(0x0C003014, 4), 0x02000008u);
    CHECK_EQ(bus.read(0x0C003018, 4), 0x01000018u);
    CHECK_EQ(bus.read(0x0C0030FC, 4), 0x010000FCu);
    CHECK_EQ(bus.read(0x0C003100, 4), 0u);          // nobody: 0, and a line in the log
    CHECK_EQ(bus.read(0x0C002002, 2), 2u);          // the width cuts the rest
    CHECK_EQ(bus.read(0x08000000, 4), 0x04000000u);
    CHECK_EQ(bus.read(0x0BFFFFFC, 4), 0x04FFFFFCu);
    CHECK_EQ(bus.read(0x2000000C, 4), 0x0500000Cu);
    CHECK_EQ(bus.read(0x20000010, 4), 0u);
    bus.write(0x0C00300E, 0x12345678, 2);
    CHECK(fifo.last.offset == 2 && fifo.last.value == 0x5678 && fifo.last.bytes == 2);
    bus.write(0x0D000000, 1, 4);
    bus.attach(0x0C003000, 0x1000, vi);             // the last one attached wins
    CHECK_EQ(bus.read(0x0C00300C, 4), 0x0300000Cu);
    CHECK_EQ(bus.read(0x0C003FFC, 4), 0x03000FFCu);
    bus.attach(0x0C003040, 0, pi);                  // refused
    CHECK_EQ(bus.read(0x0C003040, 4), 0x03000040u);
}

// The table and a plain list give the same answers, whatever lies over what.
TEST_CASE(table_and_list_agree) {
    std::mt19937 random(20260);
    const uint32_t sizes[] = {1, 2, 4, 12, 0x14, 0x40, 0x44, 0x80, 0x100, 0x400, 0x1000, 0x1040, 0x3000, 0x10000};
    for (int round = 0; round < 20; ++round) {
        bridge::BusImpl bus;
        PlainBus plain;
        std::vector<std::unique_ptr<Echo>> devices;
        const auto attach = [&](uint32_t first, uint32_t bytes) {
            devices.push_back(std::make_unique<Echo>(uint32_t(devices.size())));
            bus.attach(first, bytes, *devices.back());
            plain.attach(first, bytes, *devices.back());
        };
        attach(0x07FF0000, 0x06020000);             // below everything, so that no address is without a device
        int wrong = 0;
        for (int n = 0; n < 60; ++n) {
            const uint32_t area = random() % 3 == 0 ? 0x07FFF000 : random() % 2 ? 0x0C000000 : 0x0DFFC000;
            attach(area + (random() % 0x2800) * 4 + (random() % 4 == 0 ? random() % 4 : 0), sizes[random() % std::size(sizes)]);
            for (int k = 0; k < 200; ++k) {
                const uint32_t at = area + random() % 0x14000;
                if (at < 0x0E010000 && bus.read(at, 4) != plain.read(at, 4)) ++wrong;
            }
        }
        CHECK_EQ(wrong, 0);
    }
}

TEST_CASE(registers_of_the_program) {
    const auto guest = make_guest(true);
    FakeDevice a, b, efb;
    using Access = FakeDevice::Access;
    guest->bus().attach(0x0C005000, 0x100, a);
    guest->bus().attach(0x0D006800, 0x80, b);
    guest->bus().attach(0x08000000, 64u << 20, efb);
    a.values[0x0A] = 0xFFFF8001;
    CHECK_EQ(load(*guest, 0xCC00500A, 2), 0x8001u);
    store(*guest, 0xCC00500A, 0x1234, 2);
    store(*guest, 0xCC005020, 0xAABBCCDD, 4);       // two registers of 16 bits in one access
    store(*guest, 0xCC005031, 0x7F, 1);
    store(*guest, 0xCD006804, 0x0102030405060708, 8);
    b.values[0x10] = 0x11111111;
    b.values[0x14] = 0x22222222;
    CHECK_EQ(load(*guest, 0xCD006810, 8), 0x1111111122222222u);
    store(*guest, 0xC8000004, 0x00FF00FF, 4);
    CHECK(a.log == (std::vector<Access>{{'r', 0x0A, 0xFFFF8001, 2}, {'w', 0x0A, 0x1234, 2}, {'w', 0x20, 0xAABBCCDD, 4}, {'w', 0x31, 0x7F, 1}}));
    CHECK(b.log == (std::vector<Access>{{'w', 4, 0x01020304, 4}, {'w', 8, 0x05060708, 4}, {'r', 0x10, 0x11111111, 4}, {'r', 0x14, 0x22222222, 4}}));
    CHECK(efb.log == (std::vector<Access>{{'w', 4, 0x00FF00FF, 4}}));
    CHECK_EQ(load(*guest, 0xCC007000, 4), 0u);      // nobody there
}

TEST_CASE(the_same_memory_twice) {
    const auto guest = make_guest(true);
    uint8_t* const base = guest->base();
    store(*guest, 0xC0001000, 0x1122334455667788, 8);
    CHECK(base[0x80001000] == 0x11 && base[0x80001007] == 0x88);
    base[0x80001003] = 0x99;
    CHECK_EQ(load(*guest, 0xC0001000, 4), 0x11223399u);
    CHECK_EQ(load(*guest, 0xC0001003, 1), 0x99u);
    CHECK_EQ(load(*guest, 0xC0001002, 2), 0x3399u);
    store(*guest, 0xD3FFFFFC, 0xCAFEBABE, 4);
    CHECK_EQ(get(*guest, 0x93FFFFFC), 0xCAFEBABEu);
    store(*guest, 0xE0003FFE, 0x4321, 2);
    CHECK(base[0xE0003FFE] == 0x43 && load(*guest, 0xE0003FFE, 2) == 0x4321);
    // Behind the end of each: nothing.
    store(*guest, 0xC1800000, 1, 4);
    store(*guest, 0xD4000000, 1, 4);
    store(*guest, 0xE0003FFE, 0xFFFFFFFF, 4);
    CHECK(load(*guest, 0xC17FFFFE, 4) == 0 && load(*guest, 0xD4000000, 4) == 0 && load(*guest, 0xE0004000, 4) == 0 && load(*guest, 0xF0000000, 8) == 0);
    CHECK_EQ(load(*guest, 0xE0003FFE, 2), 0x4321u);

    const auto cube = make_guest(false);            // no second memory
    store(*cube, 0xD0000000, 1, 4);
    CHECK_EQ(load(*cube, 0xD0000000, 4), 0u);
}

TEST_CASE(write_gather_pipe) {
    const auto guest = make_guest();
    store(*guest, 0xCC008000, 1, 4);                // nobody takes it yet
    for (int n = 0; n < 7; ++n) store(*guest, 0xCC008000, 0, 4);
    FakePipe pipe;
    guest->set_pipe(&pipe);
    ppc::PPCPipe& waiting = *guest->context().pipe;
    CHECK_EQ(waiting.count, 0u);
    store(*guest, 0xCC008000, 0x98, 1);
    store(*guest, 0xCC008000, 0x0003, 2);
    store(*guest, 0xCC008000, 0x3F800000, 4);
    store(*guest, 0xCC008000, 0x0102030405060708, 8);
    store(*guest, 0xCC008004, 0x11121314, 4);       // the address inside the page does not matter
    CHECK(waiting.count == 19 && pipe.blocks == 0);
    store(*guest, 0xCC008000, 0x2122232425262728, 8);
    store(*guest, 0xCC008000, 0x3132333435363738, 8);
    CHECK(waiting.count == 3 && pipe.blocks == 1);
    const std::vector<uint8_t> want = {0x98, 0, 3, 0x3F, 0x80, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 0x11, 0x12, 0x13, 0x14,
                                       0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x31, 0x32, 0x33, 0x34, 0x35};
    CHECK(pipe.bytes == want);
    CHECK_EQ(waiting.bytes[0], 0x36);
    guest->context().hooks->syscall(guest->context(), guest->base());           // sc and sync push nothing out
    CHECK(waiting.count == 3 && pipe.blocks == 1);
    CHECK_EQ(mfspr(*guest, 921), 0x0C008000u);      // nothing the program has to wait for
    mtspr(*guest, 921, 0x0C008000);                 // starts it anew: the rest is dropped
    CHECK(waiting.count == 0 && pipe.blocks == 1);
    // The recompiled stores that are known to go there use the same bytes and only ask for a full block to be taken.
    for (int n = 0; n < 9; ++n) ppc::ppc_pipe<uint32_t>(guest->context(), guest->base(), 0xA0A0A0A0u + uint32_t(n));
    CHECK(waiting.count == 4 && pipe.blocks == 2 && pipe.bytes.back() == 0xA7 && waiting.bytes[3] == 0xA8);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(whom_an_address_belongs_to);
RUN(table_and_list_agree);
RUN(registers_of_the_program);
RUN(the_same_memory_twice);
RUN(write_gather_pipe);
TEST_MAIN_END
