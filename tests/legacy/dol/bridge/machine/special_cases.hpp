// Memory, special registers and the locked cache.
#pragma once
#include "machine/fakes.hpp"
#include "nue_test.h"

#include <cstring>

namespace nue::legacy::dol::test {

TEST_CASE(memory) {
    std::string error;
    GuestDesc d;
    d.memory1 = 0;
    CHECK(!Guest::create(d, &error) && !error.empty());
    d.memory1 = (24u << 20) + 4096;
    CHECK(!Guest::create(d, nullptr));
    d.memory1 = 24u << 20;
    d.bus_clock = 0;
    CHECK(!Guest::create(d, &error));

    const auto cube = make_guest(false), wii = make_guest(true);
    for (Guest* g : {cube.get(), wii.get()}) {
        Memory& m = g->memory();
        CHECK(m.at(0, 4) == g->base() + 0x80000000 && m.at(0x80001234, 4) == g->base() + 0x80001234 && m.at(0xC0001234, 4) == g->base() + 0x80001234);
        CHECK(m.at(0x017FFFFC, 4) && !m.at(0x017FFFFD, 4) && !m.at(0x01800000, 1) && !m.at(0x0C000000, 4) && !m.at(0xE0000000, 4));
        const uint32_t block = g->arena().alloc(64);            // what host code allocates is no memory of the console, and lies apart from it
        CHECK(block >= 0x20000000 && block < 0x70000000 && !m.at(block, 1));
    }
    CHECK(!cube->memory().at(0x10000000, 1) && wii->memory().at(0x10000000, 1) == wii->base() + 0x90000000);
    CHECK(wii->memory().at(0x13FFFFFF, 1) && !wii->memory().at(0x14000000, 1) && wii->memory().at(0x90000010, 4) == wii->base() + 0x90000010);
    CHECK(cube->clock().rate() == 40500000 && wii->clock().rate() == 60750000);
    CHECK(&guest_of(cube->context()) == cube.get() && &guest_of(wii->context()) == wii.get());
    CHECK_EQ(cube->context().msr & 0x8000, 0u);                 // a program begins with interrupts off
}

TEST_CASE(special_registers) {
    const auto cube = make_guest(false), wii = make_guest(true);
    Guest& g = *cube;
    CHECK(mfspr(g, 287) == 0x00083214 && mfspr(*wii, 287) == 0x00087102);
    mtspr(g, 287, 1);
    CHECK_EQ(mfspr(g, 287), 0x00083214u);
    mtspr(g, 1008, 0x0011CC64);                                 // HID0 with both flash invalidations: done, and no longer set
    CHECK_EQ(mfspr(g, 1008), 0x0011C064u);
    mtspr(g, 1017, 0x80000001);                                 // L2CR: the program waits for its lowest bit to go
    CHECK_EQ(mfspr(g, 1017), 0x80000000u);
    CHECK(mfspr(*wii, 1011) == 0x83900000 && mfspr(g, 1011) == 0);
    CHECK_EQ(mfspr(g, 536), 0x80001FFFu);                       // DBAT0U
    mtspr(g, 543, 0x12345678);
    mtspr(g, 953, 77);                                          // PMC1, and what a user program reads of it
    CHECK(mfspr(g, 543) == 0x12345678 && mfspr(g, 953) == 77 && mfspr(g, 937) == 77);
    mtspr(g, 1022, 1);                                          // the thermometer on, and a threshold of 127 degrees
    mtspr(g, 1020, 127u << 23 | 1);
    CHECK_EQ(mfspr(g, 1020) & 0xC0000000, 0x40000000u);
    mtspr(g, 1020, 1);
    CHECK_EQ(mfspr(g, 1020) & 0xC0000000, 0xC0000000u);
    mtspr(g, 1023, 5);                                          // nobody knows it: the log says so, and it keeps the number
    CHECK_EQ(mfspr(g, 1023), 5u);
}

TEST_CASE(locked_cache) {
    const auto guest = make_guest();
    Guest& g = *guest;
    uint8_t* const base = g.base();
    for (uint32_t n = 0; n < 8192; ++n) base[0x80100000 + n] = uint8_t(n * 7 + (n >> 8));
    const auto dma = [&](uint32_t memory, uint32_t cache, uint32_t lines, bool into_cache) {
        mtspr(g, 922, (memory & 0x1FFFFFE0) | lines >> 2);
        mtspr(g, 923, cache | (lines & 3) << 2 | (into_cache ? 0x10u : 0u) | 2);
    };
    dma(0x80100020, 0xE0000040, 5, true);
    CHECK(std::memcmp(base + 0xE0000040, base + 0x80100020, 5 * 32) == 0 && base[0xE0000040 + 5 * 32] == 0);
    CHECK_EQ(mfspr(g, 923) & 2, 0u);                            // the console queues them; here it is done
    dma(0x80200000, 0xE0000040, 5, false);
    CHECK(std::memcmp(base + 0x80200000, base + 0x80100020, 5 * 32) == 0 && base[0x80200000 + 5 * 32] == 0);
    dma(0x80100000, 0xE0001000, 0, true);                       // 0 is 128 lines
    CHECK(std::memcmp(base + 0xE0001000, base + 0x80100000, 4096) == 0 && base[0xE0002000] == 0);
    dma(0x80100000, 0xE0003FE0, 2, true);                       // over its end: refused
    CHECK_EQ(base[0xE0003FE0], 0);
    mtspr(g, 922, 0x00100000);
    mtspr(g, 923, 0xE0000010);                                  // no trigger
    CHECK_EQ(base[0xE0000000], 0);
}

}  // namespace nue::legacy::dol::test
