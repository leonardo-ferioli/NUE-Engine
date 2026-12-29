// DMAC. Copies are compared with ones that the test makes itself, a byte after the other; times are counted from the two numbers of OnChipSettings.
#include "onchip_support.hpp"

#include <algorithm>

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
namespace machine = nue::legacy::machine;

namespace {

constexpr uint32_t kFrom = 0x0C100000, kTo = 0x0C200000;
constexpr uint32_t kSizes[5] = {8, 1, 2, 4, 32};                   // by the number that CHCR has in bits 6 to 4
constexpr uint32_t kFixed = 0, kUp = 1, kDown = 2;

constexpr uint32_t of(uint32_t reg, unsigned channel) { return reg + channel * 0x10; }
// A channel that asks for itself (RS 4), switched on.
constexpr uint32_t copying(uint32_t size, uint32_t from, uint32_t to) { return to << 14 | from << 12 | 4u << 8 | size << 4 | 1u; }

uint8_t pattern(uint32_t i) { return uint8_t(i * 7 + (i >> 8) * 31 + (i >> 16) * 101 + 5); }

// Two bytes a cycle there and back, so that times are easy to say: 10 cycles for each access, and 3 more for every eight bytes after the first eight.
system::OnChipSettings easy() {
    system::OnChipSettings s;
    s.dma_access = 10;
    s.dma_beat = 3;
    return s;
}

struct Copy : Rig {
    explicit Copy(const system::OnChipSettings& settings = easy()) : Rig(settings) {
        for (uint32_t i = kFrom - kMemory - 0x1000; i < kTo - kMemory + 0x10000; ++i) bus.bytes()[i] = pattern(i);                 // around the places that the tests use
    }
    void start(unsigned channel, uint32_t from, uint32_t to, uint32_t units, uint32_t chcr) {
        set32(of(SAR, channel), from);
        set32(of(DAR, channel), to);
        set32(of(DMATCR, channel), units);
        set32(of(CHCR, channel), chcr);
    }
    uint8_t& at(uint32_t address) { return bus.bytes()[address - kMemory]; }
};

// Takes whatever comes, and remembers how wide it was.
class Port final : public machine::Device {
public:
    std::vector<std::pair<uint32_t, unsigned>> reads, writes;
    std::vector<uint64_t> values;
    uint64_t read(uint32_t address, unsigned bytes) override {
        reads.emplace_back(address, bytes);
        return 0x11223344 * uint64_t(reads.size());
    }
    void write(uint32_t address, uint64_t value, unsigned bytes) override {
        writes.emplace_back(address, bytes);
        values.push_back(value);
    }
};

}  // namespace

TEST_CASE(every_unit_in_every_direction) {
    for (uint32_t size = 0; size < 5; ++size) for (uint32_t from_way = kFixed; from_way <= kDown; ++from_way) for (uint32_t to_way = kFixed; to_way <= kDown; ++to_way) {
        Copy c;
        const uint32_t unit = kSizes[size], units = 37;
        // The model: unit after unit, byte after byte.
        std::vector<uint8_t> expected = c.bus.bytes();
        uint32_t from = kFrom - kMemory, to = kTo - kMemory;
        for (uint32_t i = 0; i < units; ++i) {
            for (uint32_t b = 0; b < unit; ++b) expected[to + b] = expected[from + b];
            from += from_way == kUp ? unit : from_way == kDown ? 0u - unit : 0u;
            to += to_way == kUp ? unit : to_way == kDown ? 0u - unit : 0u;
        }
        const unsigned channel = size % 4;
        if (channel == 2) c.set32(CHCR + 0x20, 0);
        c.start(channel, 0x80000000u | kFrom, 0xA0000000u | kTo, units, copying(size, from_way, to_way));
        const uint64_t time = units * (unit == 32 ? 2 * (10 + 3 * 3) : 2 * 10);
        CHECK_EQ(c.next(), time);
        c.advance(time - 1);
        CHECK_EQ(c.get32(of(CHCR, channel)) & 2, 0u);
        c.advance(1);
        CHECK_EQ(c.get32(of(CHCR, channel)), copying(size, from_way, to_way) | 2);
        CHECK(c.bus.bytes() == expected);
        CHECK_EQ(c.get32(of(DMATCR, channel)), 0u);
        CHECK_EQ(c.get32(of(SAR, channel)), 0x80000000u + kMemory + from);
        CHECK_EQ(c.get32(of(DAR, channel)), 0xA0000000u + kMemory + to);
        // New bytes in main memory may be code: told once, all of them.
        const uint32_t bytes = to_way == kFixed ? unit : unit * units;
        CHECK_EQ(c.bus.code_writes.size(), size_t(1));
        if (!c.bus.code_writes.empty()) {
            CHECK_EQ(c.bus.code_writes[0].first, to_way == kDown ? kTo - unit * (units - 1) : kTo);
            CHECK_EQ(c.bus.code_writes[0].second, bytes);
        }
        CHECK(!c.up(kDma0 + channel));                             // nobody asked for the interrupt
        CHECK(c.nothing_armed());
    }
}

TEST_CASE(a_long_one_across_pages) {
    Copy c;
    std::vector<uint8_t> expected = c.bus.bytes();
    const uint32_t from = kFrom + 0xFE0, to = kTo + 0x20, units = 1000;
    std::copy_n(expected.begin() + (from - kMemory), units * 32, expected.begin() + (to - kMemory));
    c.start(3, from, to, units, copying(4, kUp, kUp));
    c.advance(units * 38);
    CHECK(c.bus.bytes() == expected);
    CHECK_EQ(c.get32(of(SAR, 3)), from + units * 32);
}

TEST_CASE(half_way) {
    Copy c;
    c.start(1, kFrom, kTo, 100, copying(3, kUp, kUp));             // words, 20 cycles each
    c.spend(20 * 30 + 19);
    CHECK_EQ(c.get32(of(DMATCR, 1)), 70u);
    CHECK_EQ(c.get32(of(SAR, 1)), kFrom + 120);
    CHECK_EQ(c.get32(of(DAR, 1)), kTo + 120);
    CHECK_EQ(c.at(kTo + 119), pattern(kFrom - kMemory + 119));     // what the registers say is what there is
    CHECK_EQ(c.at(kTo + 120), pattern(kTo - kMemory + 120));
    CHECK_EQ(c.next(), uint64_t(2000));
    // Switched off in the middle, it keeps its place, and goes on from there.
    c.set32(of(CHCR, 1), copying(3, kUp, kUp) & ~1u);
    CHECK(c.nothing_armed());
    CHECK_EQ(c.bus.code_writes.size(), size_t(1));                 // these bytes are there to stay
    c.spend(100000);
    CHECK_EQ(c.get32(of(DMATCR, 1)), 70u);
    c.set32(of(CHCR, 1), copying(3, kUp, kUp));
    c.spend(20 * 10);
    CHECK_EQ(c.get32(of(DMATCR, 1)), 60u);
    c.set32(DMAOR, 0x8200);                                        // all of them off
    c.spend(20 * 10);
    CHECK_EQ(c.get32(of(DMATCR, 1)), 60u);
    c.set32(DMAOR, 0x8201);
    c.advance(20 * 60);
    CHECK_EQ(c.get32(of(DMATCR, 1)), 0u);
    CHECK_EQ(c.at(kTo + 399), pattern(kFrom - kMemory + 399));
    CHECK_EQ(c.at(kTo + 400), pattern(kTo - kMemory + 400));
}

TEST_CASE(a_loop_that_polls_the_end) {
    Copy c;
    c.start(0, kFrom, kTo, 64, copying(4, kUp, kUp));
    unsigned turns = 0;
    while (!(c.get32(CHCR) & 2)) { c.spend(5); ++turns; }
    CHECK_EQ(turns, (64u * 38 + 4) / 5);
    CHECK_EQ(c.at(kTo + 2047), pattern(kFrom - kMemory + 2047));
}

TEST_CASE(the_interrupt_at_the_end) {
    Copy c;
    c.set16(IPRC, 0x0500);
    for (unsigned channel = 0; channel < 4; ++channel) {
        c.set32(of(CHCR, channel), 0);
        c.start(channel, kFrom, kTo, 4, copying(3, kUp, kUp) | 4);
        c.advance(79);
        CHECK_EQ(c.pending().level, 0u);
        c.advance(1);
        CHECK_EQ(c.pending().level, 5u);
        CHECK_EQ(c.pending().code, 0x640u + 0x20 * channel);
        CHECK_EQ(c.pending().source, unsigned(kDma0) + channel);
        c.set32(of(CHCR, channel), copying(3, kUp, kUp) | 4 | 2);  // writing a 1 leaves the flag
        CHECK_EQ(c.pending().level, 5u);
        CHECK(c.nothing_armed());                                  // and while it is up the channel stands
        c.set32(of(CHCR, channel), 0);                             // how KallistiOS answers
        CHECK_EQ(c.pending().level, 0u);
        CHECK_EQ(c.bus.count(kDma0 + channel), 1u);
    }
}

TEST_CASE(a_copy_just_behind_its_source) {
    // Libraries fill memory like this: each unit is read after the one before was written.
    Copy c;
    for (uint32_t i = 0; i < 4; ++i) c.at(kFrom + i) = uint8_t(0xA0 + i);
    c.start(0, kFrom, kFrom + 4, 5000, copying(3, kUp, kUp));
    c.advance(5000 * 20);
    unsigned wrong = 0;
    for (uint32_t i = 0; i < 4 * 5001; ++i) wrong += c.at(kFrom + i) != 0xA0 + i % 4;
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(c.at(kFrom + 4 * 5001), pattern(kFrom - kMemory + 4 * 5001));
}

TEST_CASE(devices_see_each_unit) {
    Copy c;
    Port port;
    c.bus.devices.add(0x005F0000, 0x10000, port, "port");
    for (uint32_t size = 1; size <= 3; ++size) {                   // 1, 2 and 4 bytes to one address
        const uint32_t unit = kSizes[size];
        port.writes.clear();
        port.values.clear();
        c.set32(CHCR, 0);
        c.start(0, kFrom, 0xA05F0080, 6, copying(size, kUp, kFixed));
        c.advance(1000);
        CHECK_EQ(port.writes.size(), size_t(6));
        for (size_t i = 0; i < port.writes.size(); ++i) {
            CHECK_EQ(port.writes[i].first, 0x005F0080u);
            CHECK_EQ(port.writes[i].second, unit);
            uint64_t value = 0;
            for (uint32_t b = 0; b < unit; ++b) value |= uint64_t(pattern(uint32_t(kFrom - kMemory + i * unit + b))) << 8 * b;
            CHECK_EQ(port.values[i], value);
        }
        // The same from an address that goes up on both sides: a device must not get two bytes at once where the program chose one.
        port.reads.clear();
        c.set32(CHCR, 0);
        c.start(0, 0xA05F0100, kTo, 6, copying(size, kUp, kUp));
        c.advance(1000);
        CHECK_EQ(port.reads.size(), size_t(6));
        for (size_t i = 0; i < port.reads.size(); ++i) {
            CHECK_EQ(port.reads[i].first, uint32_t(0x005F0100 + i * unit));
            CHECK_EQ(port.reads[i].second, unit);
        }
    }
    // Longer ones are a burst of words.
    port.writes.clear();
    c.set32(CHCR, 0);
    c.start(0, kFrom, 0xA05F0200, 2, copying(4, kUp, kUp));
    c.advance(1000);
    CHECK_EQ(port.writes.size(), size_t(16));
    if (port.writes.size() == 16) CHECK_EQ(port.writes[15].first, 0x005F023Cu);
}

TEST_CASE(an_address_that_does_not_fit) {
    LogOfChip log;
    Copy c;
    c.set16(IPRC, 0x0300);
    c.start(1, kFrom, kTo, 100, copying(3, kUp, kUp));
    c.spend(20 * 5);
    c.start(0, kFrom + 2, kTo, 4, copying(3, kUp, kUp));
    CHECK_EQ(c.get32(DMAOR), 0x8205u);
    CHECK_EQ(c.pending().level, 3u);
    CHECK_EQ(c.pending().code, 0x6C0u);
    CHECK_EQ(log.with("CHCR0"), 1u);
    CHECK(c.nothing_armed());                                      // the other channel stopped with it
    CHECK_EQ(c.get32(of(DMATCR, 1)), 95u);
    // The program puts the address right first, and clears the flag then.
    c.set32(SAR, kFrom);
    c.set32(DMAOR, 0x8205);
    CHECK_EQ(c.get32(DMAOR), 0x8205u);
    c.set32(DMAOR, 0x8201);
    CHECK_EQ(c.pending().level, 0u);
    c.advance(10000);
    CHECK_EQ(c.get32(CHCR) & 2, 2u);
    CHECK_EQ(c.get32(of(CHCR, 1)) & 2, 2u);
}

TEST_CASE(who_never_asks) {
    LogOfChip log;
    Copy c;
    c.start(0, kFrom, kTo, 4, (copying(3, kUp, kUp) & ~0xF00u) | 2u << 8);                              // from outside of the processor
    c.start(1, kFrom, kTo, 4, (copying(3, kUp, kUp) & ~0xF00u) | 12u << 8);                             // a timer's pin
    c.start(3, kFrom, kTo, 4, copying(6, kUp, kUp));                                                    // units of no size
    c.advance(100000);
    for (unsigned channel : {0u, 1u, 3u}) {
        CHECK_EQ(c.get32(of(CHCR, channel)) & 2, 0u);
        CHECK_EQ(c.get32(of(DMATCR, channel)), 4u);
    }
    CHECK_EQ(log.with("CHCR0"), 1u);
    CHECK_EQ(log.with("CHCR1"), 1u);
    CHECK_EQ(log.with("CHCR3"), 1u);
}

TEST_CASE(channel_2_for_holly) {
    Copy c;
    system::DmaChannel2& channel = c.chip;
    CHECK(channel.open());                                         // as the boot ROM leaves it
    c.set16(IPRC, 0x0600);
    c.start(2, 0x8C345680, 0, 0x20, 0x1000 | 2u << 8 | 4u << 4 | 4 | 1);
    CHECK(c.nothing_armed());                                      // it waits to be asked
    CHECK(channel.open());
    CHECK_EQ(channel.source(), 0x0C345680u);
    channel.finished(0x400);
    CHECK_EQ(c.get32(of(CHCR, 2)) & 2, 2u);
    CHECK_EQ(c.get32(of(DMATCR, 2)), 0u);
    CHECK_EQ(c.get32(of(SAR, 2)), 0x8C345A80u);
    CHECK_EQ(c.pending().code, 0x680u);
    CHECK(!channel.open());                                        // until the flag is cleared
    c.set32(of(CHCR, 2), 0);
    CHECK_EQ(c.pending().level, 0u);
    CHECK(!channel.open());                                        // switched off
    c.set32(of(CHCR, 2), 0x12C1);
    CHECK(channel.open());
    c.set32(DMAOR, 0x8001);                                        // another order of the channels: Holly refuses that
    CHECK(!channel.open());
    c.set32(DMAOR, 0x8200);
    CHECK(!channel.open());
    c.set32(DMAOR, 0x8201);
    CHECK(channel.open());
}

TEST_CASE(at_once) {
    system::OnChipSettings s;
    s.dma_access = s.dma_beat = 0;
    Copy c(s);
    c.start(0, kFrom, kTo, 64, copying(4, kUp, kUp) | 4);
    CHECK_EQ(c.get32(CHCR) & 2, 2u);
    CHECK_EQ(c.at(kTo + 2047), pattern(kFrom - kMemory + 2047));
    CHECK(c.up(kDma0));
    CHECK(c.nothing_armed());
}

TEST_CASE(gone_with_a_reset) {
    Copy c;
    c.set16(IPRC, 0x0F00);
    c.start(0, kFrom, kTo, 4, copying(3, kUp, kUp) | 4);
    c.start(1, kFrom, kTo + 0x1000, 400, copying(3, kUp, kUp) | 4);
    c.advance(100);
    CHECK(c.up(kDma0));
    c.chip.reset();
    CHECK(!c.up(kDma0));
    CHECK(c.nothing_armed());
    CHECK_EQ(c.pending().level, 0u);
    CHECK_EQ(c.get32(of(CHCR, 1)), 0u);
    CHECK_EQ(c.get32(DMAOR), 0x8201u);
    CHECK(static_cast<system::DmaChannel2&>(c.chip).open());
}

TEST_MAIN_BEGIN
    RUN(every_unit_in_every_direction);
    RUN(a_long_one_across_pages);
    RUN(half_way);
    RUN(a_loop_that_polls_the_end);
    RUN(the_interrupt_at_the_end);
    RUN(a_copy_just_behind_its_source);
    RUN(devices_see_each_unit);
    RUN(an_address_that_does_not_fit);
    RUN(who_never_asks);
    RUN(channel_2_for_holly);
    RUN(at_once);
    RUN(gone_with_a_reset);
TEST_MAIN_END
