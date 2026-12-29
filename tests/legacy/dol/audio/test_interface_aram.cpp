// Audio memory and its DMA: the way there and back, how long it takes, and how the SDK finds out how much there is.
#include "nue_test.h"
#include "test_common.hpp"

#include <algorithm>

using namespace audio_test;

namespace {
void fill(Memory& memory, uint32_t address, uint32_t bytes, uint32_t seed) {
    uint8_t* p = memory.at(address, bytes);
    for (uint32_t i = 0; i < bytes; ++i) p[i] = uint8_t((seed = seed * 1103515245 + 12345) >> 16);
}
bool same(Memory& memory, uint32_t a, uint32_t b, uint32_t bytes) { return std::memcmp(memory.at(a, bytes), memory.at(b, bytes), bytes) == 0; }
}  // namespace

TEST_CASE(there_and_back) {
    Sound s;
    Memory& memory = s.console.memory;
    fill(memory, 0x100000, 0x20000, 1);
    fill(memory, 0x200000, 0x20040, 2);
    s.cpu.control(0x0954);
    s.cpu.audio_ram_dma(0x100000, 0x123440, 0x20000, false);
    CHECK_EQ(std::memcmp(s.dsp->audio_ram()->bytes().data() + 0x123440, memory.at(0x100000, 0x20000), 0x20000), 0);
    s.console.clock.advance(1000000);
    CHECK_EQ(s.raised(), 1u);
    s.cpu.acknowledge(Processor::kAram);
    s.cpu.audio_ram_dma(0x200020, 0x123440, 0x20000, true);
    s.console.clock.advance(1000000);
    CHECK_EQ(s.raised(), 2u);
    CHECK(same(memory, 0x100000, 0x200020, 0x20000));
    fill(memory, 0x300000, 0x20040, 2);                             // and nothing around it
    CHECK(same(memory, 0x200000, 0x300000, 0x20));
    CHECK(same(memory, 0x220020, 0x320020, 0x20));
    CHECK_EQ(s.dsp->audio_ram()->bytes().size(), size_t(16) << 20);
}

TEST_CASE(how_long_it_takes) {
    Sound s;
    s.cpu.control(0x0954);
    s.cpu.audio_ram_dma(0x100000, 0, 0x8000, false);                // 1024 times 246 cycles of a 486 MHz processor: 20,992 ticks
    CHECK(s.cpu.control() & 0x200);
    CHECK_EQ(s.cpu.read(0x28), 0u);
    s.console.clock.advance(20991);
    CHECK(!s.line());
    CHECK(s.cpu.control() & 0x200);
    s.console.clock.advance(1);
    CHECK(s.line());
    CHECK(!(s.cpu.control() & 0x200));
    s.cpu.acknowledge(Processor::kAram);
    CHECK(!s.line());

    s.cpu.audio_ram_dma(0x100000, 0, 0x8000, false);                // two at once: one after the other
    s.cpu.audio_ram_dma(0x108000, 0x8000, 0x4000, false);
    s.console.clock.advance(20992);
    CHECK_EQ(s.raised(), 2u);
    CHECK(s.cpu.control() & 0x200);
    s.cpu.acknowledge(Processor::kAram);
    s.console.clock.advance(10496);
    CHECK_EQ(s.raised(), 3u);
    CHECK(!(s.cpu.control() & 0x200));
}

TEST_CASE(the_sdk_measures_it) {                                    // ARInit: is there anything behind the 16 MiB, or are they seen again there?
    Sound s;
    Memory& memory = s.console.memory;
    s.cpu.control(0x0804);
    CHECK_EQ(s.cpu.read(0x16) & 1, 1u);                             // it waits for this one
    CHECK_EQ(s.cpu.read(0x1A), 156u);
    s.cpu.write(0x12, (s.cpu.read(0x12) & ~0x3Fu) | 0x23);
    CHECK_EQ(s.cpu.read(0x12), 0x23u);
    fill(memory, 0x3000, 32, 7);
    fill(memory, 0x4000, 32, 8);
    const auto dma = [&s](uint32_t main, uint32_t aram, bool to_main) {
        s.cpu.audio_ram_dma(main, aram, 32, to_main);
        s.console.clock.advance(100);
        CHECK(s.cpu.raised(Processor::kAram));
        s.cpu.acknowledge(Processor::kAram);
    };
    dma(0x4000, 0, false);
    for (const uint32_t behind : {0x1000000u, 0x1200000u, 0x2000000u, 0x1000200u, 0x1400000u}) {
        dma(0x3000, behind, false);
        fill(memory, 0x5000, 32, 9);
        dma(0x5000, behind, true);
        CHECK(!same(memory, 0x3000, 0x5000, 32));
    }
    dma(0x5000, 0, true);                                           // nothing of that came round to the beginning
    CHECK(same(memory, 0x4000, 0x5000, 32));
    fill(memory, 0x6000, 64, 10);
    s.cpu.audio_ram_dma(0x6000, 0xFFFFE0, 64, false);               // over the end
    s.cpu.audio_ram_dma(0x7000, 0xFFFFE0, 64, true);
    CHECK(same(memory, 0x6000, 0x7000, 32));
    const uint8_t* behind = memory.at(0x7020, 32);
    CHECK(std::all_of(behind, behind + 32, [](uint8_t b) { return b == 0; }));
}

TEST_CASE(main_memory_ends) {
    Sound s;
    s.cpu.audio_ram_dma(0x017FFFE0, 0, 0x40, false);
    s.console.clock.advance(100);
    CHECK(s.cpu.raised(Processor::kAram));                          // a game that waits goes on
}

TEST_CASE(the_wii_has_none) {
    Sound s(true);
    CHECK(s.dsp->audio_ram() == nullptr);
    Memory& memory = s.console.memory;
    fill(memory, 0x3000, 64, 3);
    s.cpu.audio_ram_dma(0x3000, 0x800, 64, false);
    CHECK(same(memory, 0x3000, 0x10000800, 64));                    // the DMA reaches its second memory
    s.cpu.audio_ram_dma(0x4000, 0x800, 64, true);
    CHECK(same(memory, 0x3000, 0x4000, 64));
    s.console.clock.advance(1000);
    CHECK(s.cpu.raised(Processor::kAram));
}

TEST_MAIN_BEGIN
RUN(there_and_back);
RUN(how_long_it_takes);
RUN(the_sdk_measures_it);
RUN(main_memory_ends);
RUN(the_wii_has_none);
TEST_MAIN_END
