// The board as a title sees it through the kernel: the two-wire bus, configuration space, ports, the network's cable.
#include "test_core.hpp"
#include "hal/smbus.hpp"

using namespace core_test;

struct Bus {
    Console c;
    uint32_t value;
    uint32_t status = 0;
    explicit Bus(SystemConfig config = {}) : c(std::move(config)), value(c.memory(4)) {}
    uint32_t read(uint8_t address, uint8_t command, bool two = false) {
        c.word(value) = 0xCCCCCCCC;
        status = c.call("HalReadSMBusValue", {address, command, two ? 1u : 0u, value});
        return c.word(value);
    }
    uint32_t write(uint8_t address, uint8_t command, uint32_t v, bool two = false) { return c.call("HalWriteSMBusValue", {address, command, two ? 1u : 0u, v}); }
};

TEST_CASE(system_controller) {
    Bus b;
    // Three characters, one at each read, and from the beginning after a write
    CHECK(b.read(0x21, 0x01) == 'P' && b.read(0x20, 0x01) == '0' && b.read(0x21, 0x01) == '5' && b.read(0x21, 0x01) == 'P');
    CHECK_EQ(b.write(0x20, 0x01, 0), 0u);
    CHECK(b.read(0x21, 0x01) == 'P' && b.status == 0);
    CHECK_EQ(b.read(0x21, 0x04), 1u);                       // component cable
    CHECK_EQ(b.read(0x21, 0x03), 0x60u);                    // a disc is in
    CHECK(b.read(0x21, 0x09) == 45 && b.read(0x21, 0x0A) == 38);
    CHECK_EQ(b.read(0x21, 0x09, true), 45u | 38u << 8);     // a register and the next one
    CHECK_EQ(b.read(0x21, 0x11), 0u);
    // What was written comes back: fan, lights, error, scratch
    static constexpr struct { uint8_t to, from; } kKept[] = {{0x05, 0x05}, {0x06, 0x06}, {0x06, 0x10}, {0x07, 0x07}, {0x08, 0x08}, {0x0E, 0x0F}, {0x1B, 0x1B}};
    uint32_t v = 0x11;
    for (const auto& r : kKept) {
        CHECK_EQ(b.write(0x20, r.to, ++v), 0u);
        CHECK_EQ(b.read(0x21, r.from), v);
    }
    CHECK_EQ(b.write(0x20, 0x07, 0xF001, true), 0u);
    CHECK(b.read(0x21, 0x07) == 1 && b.read(0x21, 0x08) == 0xF0);
    CHECK_EQ(b.c.call("HalWriteSMCScratchRegister", {0x04}), 0u);
    CHECK_EQ(b.read(0x21, 0x1B), 4u);
    CHECK(!b.c.said("system controller"));
    CHECK(b.read(0x21, 0x77) == 0 && b.status == 0 && b.c.said("reads register 77 of the system controller"));
    b.write(0x20, 0x78, 5);
    CHECK(b.c.said("writes 05 to register 78 of the system controller"));
}

TEST_CASE(cables) {
    static constexpr struct { uint32_t pack, cable; } kCables[] = {{1, 6}, {2, 3}, {3, 0}, {4, 1}, {5, 2}, {6, 4}};
    for (const auto& x : kCables) {
        Bus b({.av_pack = x.pack});
        CHECK_EQ(b.read(0x21, 0x04), x.cable);
        CHECK_EQ(b.c.word(b.c.variable("HalBootSMCVideoMode")), x.cable);
    }
}

TEST_CASE(other_chips) {
    Bus b;
    CHECK(b.read(0x99, 0x00) == 38 && b.read(0x99, 0x01) == 45 && b.read(0x99, 0xFE) == 0x41);
    CHECK_EQ(b.write(0x8A, 0x42, 0x99), 0u);
    CHECK(b.read(0x8B, 0x42) == 0x99 && b.read(0x8B, 0x43) == 0);
    // The encoders of other boards are not there; that is how a title finds out which one it has.
    for (const uint8_t address : {uint8_t(0xD4), uint8_t(0xE0)}) {
        CHECK(b.read(address, 0) == 0 && b.status == uint32_t(kStatusIoDeviceError));
        CHECK_EQ(b.write(address, 0, 1), uint32_t(kStatusIoDeviceError));
    }
    CHECK(b.c.said("no chip answers at D4"));
}

TEST_CASE(tray) {
    Bus b;
    const uint32_t state = b.c.memory(8), count = state + 4;
    const auto is = [&](uint32_t what, uint32_t changes) {
        return b.c.call("HalReadSMCTrayState", {state, count}) == 0 && b.c.word(state) == what && b.c.word(count) == changes;
    };
    CHECK(is(0x60, 0));
    b.write(0x20, 0x0C, 0);
    CHECK(is(0x10, 1));
    b.write(0x20, 0x0C, 0);                                 // it is open already
    CHECK(is(0x10, 1));
    b.write(0x20, 0x0C, 1);
    CHECK(is(0x60, 2));
    b.c.word(count) = 0xCCCCCCCC;
    CHECK_EQ(b.c.call("HalReadSMCTrayState", {state, 0}), 0u);
    CHECK_EQ(b.c.word(count), 0xCCCCCCCCu);

    Bus empty({.disc = ""});
    CHECK_EQ(empty.read(0x21, 0x03), 0x40u);
    empty.write(0x20, 0x0C, 0);
    empty.write(0x20, 0x0C, 1);
    CHECK_EQ(empty.read(0x21, 0x03), 0x40u);
}

// ---- configuration space
struct Pci {
    Console c;
    uint32_t buffer = c.memory(64);
    uint32_t read(uint32_t bus, uint32_t device, uint32_t function, uint32_t at, uint32_t bytes = 4) {
        c.word(buffer) = c.word(buffer + 4) = 0xCCCCCCCC;
        c.call("HalReadWritePCISpace", {bus, device | function << 5, at, buffer, bytes, 0});
        return c.word(buffer);
    }
    void write(uint32_t bus, uint32_t device, uint32_t at, uint32_t value, uint32_t bytes = 4) {
        c.word(buffer) = value;
        c.call("HalReadWritePCISpace", {bus, device, at, buffer, bytes, 1});
    }
};
TEST_CASE(devices) {
    static constexpr struct { uint32_t bus, device, function, id, kind, line, at, base; } kDevices[] = {
        {0, 0, 0, 0x02A5, 0x060000, 0, 0x10, 0},       {0, 0, 3, 0x02A6, 0x050000, 0, 0x10, 0},          {0, 1, 0, 0x01B2, 0x060100, 0, 0x10, 0x8001},
        {0, 1, 1, 0x01B4, 0x0C0500, 11, 0x14, 0xC001}, {0, 2, 0, 0x01C2, 0x0C0310, 1, 0x10, 0xFED00000}, {0, 3, 0, 0x01C2, 0x0C0310, 9, 0x10, 0xFED08000},
        {0, 4, 0, 0x01C3, 0x020000, 4, 0x10, 0xFEF00000}, {0, 5, 0, 0x01B0, 0x040100, 5, 0x10, 0xFE800000}, {0, 6, 0, 0x01B1, 0x040100, 6, 0x18, 0xFEC00000},
        {0, 9, 0, 0x01BC, 0x01018A, 14, 0x20, 0xFF61}, {0, 30, 0, 0x01B7, 0x060400, 0, 0x18, 0x00010100}, {1, 0, 0, 0x02A0, 0x030000, 3, 0x10, 0xFD000000},
    };
    Pci p;
    for (const auto& d : kDevices) {
        CHECK_EQ(p.read(d.bus, d.device, d.function, 0), 0x10DE | d.id << 16);
        CHECK_EQ(p.read(d.bus, d.device, d.function, 8) >> 8, d.kind);
        CHECK_EQ(p.read(d.bus, d.device, d.function, 0x3C) & 0xFF, d.line);
        CHECK_EQ(p.read(d.bus, d.device, d.function, d.at), d.base);
    }
    CHECK(p.read(0, 7, 0, 0) == 0xFFFFFFFF && p.read(1, 1, 0, 0) == 0xFFFFFFFF && p.read(0, 2, 1, 0) == 0xFFFFFFFF);     // nobody there
    CHECK_EQ(p.read(1, 0, 0, 0x14), 0xF0000008u);
    CHECK_EQ(p.read(0, 0, 0, 0x84), 0x03FFFFFFu);           // 64 MiB
    // How nxdk works out the processor's speed: 16.67 MHz, times one byte, through the other, times 5.5 in the processor
    const uint32_t speed = p.read(0, 0, 3, 0x6C);
    CHECK_NEAR(100e6 / 6 / (speed & 0xFF) * (speed >> 8 & 0xFF) * 5.5, 733.33e6, 0.01e6);
}
TEST_CASE(pieces) {
    Pci p;
    CHECK_EQ(p.read(0, 5, 0, 2, 2), 0xCCCC01B0u);
    CHECK_EQ(p.read(0, 5, 0, 1, 1), 0xCCCCCC10u);
    p.read(0, 5, 0, 0, 7);
    CHECK_EQ(p.c.word(p.buffer + 4) >> 24, 0xCCu);
    // The size of a range is what comes back when all ones are written; and the title puts the address back.
    p.write(0, 5, 0x10, 0xFFFFFFFF);
    CHECK_EQ(p.read(0, 5, 0, 0x10), 0xFFF80000u);           // 512 KiB
    p.write(0, 5, 0x10, 0xFE800000);
    CHECK_EQ(p.read(0, 5, 0, 0x10), 0xFE800000u);
    p.write(0, 5, 0x14, 0xFFFFFFFF);
    CHECK_EQ(p.read(0, 5, 0, 0x14), 0u);                    // it has no second one
    p.write(0, 4, 0x14, 0xFFFFFFFF);
    CHECK_EQ(p.read(0, 4, 0, 0x14), 0xFFFFFFF9u);           // eight ports
    p.write(0, 5, 0, 0x12345678);
    CHECK_EQ(p.read(0, 5, 0, 0), 0x01B010DEu);
    p.write(0, 5, 0x41, 0x00BBAA, 2);                       // two bytes in the middle of a word
    CHECK_EQ(p.read(0, 5, 0, 0x40), 0x00BBAA00u);
    p.write(0, 5, 0x43, 0xCCBB, 2);                         // and over the end of one
    CHECK(p.read(0, 5, 0, 0x40) == 0xBBBBAA00 && p.read(0, 5, 0, 0x44) == 0xCC);
    p.write(0, 7, 0x40, 1);
    CHECK_EQ(p.read(0, 7, 0, 0x40), 0xFFFFFFFFu);
}

// ---- ports: nothing is there
TEST_CASE(ports) {
    Console c;
    const uint32_t buffer = c.memory(16);
    const auto fill = [&] { std::memset(&c.byte(buffer), 0xCC, 16); };
    fill();
    c.call("READ_PORT_BUFFER_UCHAR", {0x1F0, buffer, 3});
    CHECK_EQ(c.word(buffer), 0xCC000000u);
    fill();
    c.call("READ_PORT_BUFFER_USHORT", {0x1F0, buffer, 3});
    CHECK(c.word(buffer) == 0 && c.word(buffer + 4) == 0xCCCC0000);
    fill();
    c.call("READ_PORT_BUFFER_ULONG", {0x1F0, buffer, 3});
    CHECK(c.word(buffer + 8) == 0 && c.word(buffer + 12) == 0xCCCCCCCC);
    fill();
    c.call("READ_PORT_BUFFER_ULONG", {0x1F0, buffer, 0});
    CHECK_EQ(c.word(buffer), 0xCCCCCCCCu);
    for (const char* name : {"WRITE_PORT_BUFFER_UCHAR", "WRITE_PORT_BUFFER_USHORT", "WRITE_PORT_BUFFER_ULONG"}) c.call(name, {0x1F0, buffer, 2});
    CHECK(c.said("writes 2 times 1 bytes to port 01F0") && c.said("writes 2 times 2 bytes") && c.said("writes 2 times 4 bytes"));
}

// ---- the network's cable
TEST_CASE(cable) {
    Console none;
    CHECK(none.call("PhyInitialize", {0, 0}) == 0 && none.call("PhyGetLinkState", {1}) == 0);

    uint32_t state = 1 | 2 | 8;
    int asked = 0;
    Console c({.link_state = [&] { ++asked; return state; }});
    CHECK_EQ(c.call("PhyInitialize", {0, 0}), 0u);
    CHECK_EQ(c.call("PhyGetLinkState", {0}), 11u);
    state = 0;                                              // pulled out: known when somebody looks
    CHECK_EQ(c.call("PhyGetLinkState", {0}), 11u);
    CHECK_EQ(asked, 1);
    CHECK_EQ(c.call("PhyGetLinkState", {1}), 0u);
    CHECK_EQ(c.call("PhyGetLinkState", {0}), 0u);
    state = 1;
    CHECK_EQ(c.call("PhyInitialize", {1, 0}), 0u);
    CHECK_EQ(c.call("PhyGetLinkState", {0}), 1u);
}

TEST_MAIN_BEGIN
    RUN(system_controller);
    RUN(cables);
    RUN(other_chips);
    RUN(tray);
    RUN(devices);
    RUN(pieces);
    RUN(ports);
    RUN(cable);
TEST_MAIN_END
