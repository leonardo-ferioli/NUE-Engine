// The registers of the processor itself, the pins, the counters, and what happens at addresses where little or nothing is.
#include "onchip_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

TEST_CASE(what_happened) {
    Rig c;
    for (uint32_t reg : {uint32_t(TRA), uint32_t(EXPEVT), uint32_t(INTEVT)}) CHECK_EQ(c.get32(reg), 0u);
    c.set32(TRA, 42 << 2);                                         // as the bridge does for `trapa #42`
    c.set32(EXPEVT, 0x160);
    c.set32(INTEVT, 0x400);
    CHECK_EQ(c.get32(TRA), 168u);
    CHECK_EQ(c.get32(EXPEVT), 0x160u);
    CHECK_EQ(c.get32(INTEVT), 0x400u);
    c.set32(TRA, 0xFFFFFFFF);                                      // eight bits of it exist, and twelve of the others
    c.set32(EXPEVT, 0xFFFFFFFF);
    c.set32(INTEVT, 0xFFFFFFFF);
    CHECK_EQ(c.get32(TRA), 0x3FCu);
    CHECK_EQ(c.get32(EXPEVT), 0xFFFu);
    CHECK_EQ(c.get32(INTEVT), 0xFFFu);
    CHECK_EQ(c.get16(TRA), 0x3FCu);
}

TEST_CASE(cache_control) {
    Rig c;
    std::vector<uint32_t> told;
    c.chip.on_cache_control([&](uint32_t ccr) {
        CHECK_EQ(c.get32(CCR), ccr);                               // the register has it already
        told.push_back(ccr);
    });
    c.set32(CCR, 0x0000010D);                                      // both caches on; the one for data emptied
    CHECK_EQ(c.get32(CCR), 0x105u);
    CHECK(c.bus.code_writes.empty());
    c.set32(CCR, 0x00000929);                                      // half of the one for data is memory; the one for instructions emptied
    CHECK_EQ(c.get32(CCR), 0x121u);
    CHECK_EQ(c.bus.code_writes.size(), size_t(1));
    CHECK(!c.bus.code_writes.empty() && c.bus.code_writes[0] == std::make_pair(kMemory, kRamBytes));
    CHECK(told == std::vector<uint32_t>({0x105, 0x121}));
    c.set32(CCR, 0xFFFFFFFF);
    CHECK_EQ(c.get32(CCR), 0x81A7u);                               // what the manual names, without the two that read as 0
    c.chip.reset();
    CHECK_EQ(told.back(), 0u);
}

TEST_CASE(store_queues) {
    Rig c;
    std::vector<std::pair<unsigned, uint32_t>> told;
    c.chip.on_queue_target([&](unsigned queue, uint32_t qacr) { told.emplace_back(queue, qacr); });
    CHECK_EQ(c.get32(QACR0), 0x10u);                               // the tile accelerator, area 4
    c.set32(QACR0, 0x0C);
    c.set32(QACR1, 0xFFFFFFFF);
    CHECK_EQ(c.get32(QACR0), 0x0Cu);
    CHECK_EQ(c.get32(QACR1), 0x1Cu);
    CHECK(told == (std::vector<std::pair<unsigned, uint32_t>>{{0u, 0x0Cu}, {1u, 0x1Cu}}));
    c.chip.reset();
    CHECK(told.size() == 4 && told[2] == std::make_pair(0u, uint32_t(0x10)) && told[3] == std::make_pair(1u, uint32_t(0x10)));
}

TEST_CASE(versions_and_translation) {
    LogOfChip log;
    Rig c;
    CHECK_EQ(c.get32(PVR), 0x040205C1u);
    CHECK_EQ(c.get32(PRR), 0u);
    c.set32(PVR, 5);
    c.set32(PVR, 6);
    CHECK_EQ(c.get32(PVR), 0x040205C1u);
    CHECK_EQ(log.with("PVR"), 1u);
    c.set32(MMUCR, 4);                                             // forgets all pages: programs do that without wanting any
    CHECK_EQ(c.get32(MMUCR), 0u);
    CHECK_EQ(log.with("MMUCR"), 0u);
    c.set32(MMUCR, 0x101);
    c.set32(MMUCR, 0x101);
    CHECK_EQ(c.get32(MMUCR), 0x101u);
    CHECK_EQ(log.with("MMUCR"), 1u);
}

TEST_CASE(the_cable) {
    // As vid_check_cable of KallistiOS asks: pins 8 and 9 are inputs without a resistor.
    for (uint32_t cable = 0; cable < 4; ++cable) {
        system::OnChipSettings s;
        s.cable = system::VideoCable(cable);
        Rig c(s);
        c.set32(PCTRA, (c.get32(PCTRA) & 0xFFF0FFFF) | 0x000A0000);
        CHECK_EQ(c.get16(PDTRA) >> 8 & 3, cable);
        CHECK_EQ(c.get8(PDTRA + 1) & 3, cable);
    }
    Rig c;
    CHECK_EQ(c.get16(PDTRA) >> 8 & 3, 3u);                         // a television, when nobody says anything
    c.chip.set_cable(system::VideoCable::vga);
    CHECK_EQ(c.get16(PDTRA) >> 8 & 3, 0u);
}

TEST_CASE(two_pins_that_are_tied_together) {
    // What the console's boot ROM tries: with a resistor on one of them both are high; what one drives, the other one shows.
    Rig c;
    const auto pins = [&](uint32_t control, uint32_t data) {
        c.set32(PCTRA, 0x000A03F0 | control);
        c.set16(PDTRA, data);
        return c.get16(PDTRA) & 3;
    };
    CHECK_EQ(pins(0x8, 0), 3u);
    CHECK_EQ(pins(0xB, 3), 3u);
    CHECK_EQ(pins(0xB, 2), 0u);
    CHECK_EQ(pins(0xC, 2), 3u);
    CHECK_EQ(pins(0xC, 1), 0u);
    CHECK_EQ(pins(0xA, 3), 0u);                                    // neither drives, neither has a resistor
    // A pin that is an output shows what was written, half of the register or all of it.
    c.set32(PCTRA, 0x000A4000);
    c.set16(PDTRA, 0x0080);
    CHECK_EQ(c.get16(PDTRA) & 0x80, 0x80u);
    c.set8(PDTRA + 1, 0);
    CHECK_EQ(c.get16(PDTRA) & 0x80, 0x80u);
    c.set8(PDTRA, 0);
    CHECK_EQ(c.get16(PDTRA) & 0x80, 0u);
}

TEST_CASE(refreshing_memory) {
    // A 16th of the bus's 100 MHz, 32 processor cycles; it begins again after 0x5E: 95 counts for each refresh.
    Rig c;
    c.spend(32 * 95 * 10 + 32 * 7);
    CHECK_EQ(c.get16(RFCR), 10u);
    CHECK_EQ(c.get16(RTCNT), 7u);
    CHECK_EQ(c.get16(RTCSR), 0x90u);                               // it has been there
    c.set16(RTCSR, 0xA510);
    CHECK_EQ(c.get16(RTCSR), 0x10u);
    // As a program does that waits for some refreshes: the count to 0, then until it is there.
    c.set16(RFCR, 0xA400);
    CHECK_EQ(c.get16(RFCR), 0u);
    unsigned turns = 0;
    while (c.get16(RFCR) < 15) { c.spend(100); ++turns; }
    CHECK_EQ(turns, (32 * (95 * 15 - 7) + 99u) / 100);
    // Without the pattern nothing is written; with another clock it goes at another pace; the limit is 1024.
    LogOfChip log;
    c.set16(RFCR, 0);
    c.set16(RTCNT, 0x0011);
    CHECK_EQ(log.with("RFCR"), 1u);
    CHECK_EQ(log.with("RTCNT"), 1u);
    CHECK(c.get16(RFCR) >= 15);
    c.set16(RTCOR, 0xA500 | 9);
    c.set16(RTCSR, 0xA500 | 1 << 3);                               // 8 cycles each, 10 for each refresh
    c.set16(RTCNT, 0xA500);
    c.set16(RFCR, 0xA400);
    c.spend(80 * 1023);
    CHECK_EQ(c.get16(RFCR), 1023u);
    CHECK_EQ(c.get16(RTCSR), 0x88u);
    c.spend(80 * 3);
    CHECK_EQ(c.get16(RFCR), 2u);
    CHECK_EQ(c.get16(RTCSR), 0x8Cu);
}

TEST_CASE(counters_for_measuring) {
    // As KallistiOS sets the first one up for its clock: stopped, emptied, started with the time in processor cycles.
    Rig c;
    c.spend(1000);
    c.set16(PMCR1, 0);
    c.set16(PMCR1, 0x2000);
    CHECK_EQ(c.get16(PMCR1), 0u);
    c.set16(PMCR1, 0xC000 | 0x23);
    CHECK_EQ(c.get16(PMCR1), 0xC023u);
    c.spend(12345);
    CHECK_EQ(c.get32(PMCTR1L), 12345u);
    CHECK_EQ(c.get32(PMCTR1H), 0u);
    c.spend(uint64_t(5) << 32);
    CHECK_EQ(c.get32(PMCTR1L), 12345u);
    CHECK_EQ(c.get32(PMCTR1H), 5u);
    c.set16(PMCR1, 0x23);                                          // stopped, it keeps what it has
    c.spend(500);
    CHECK_EQ(c.get32(PMCTR1L), 12345u);
    c.set16(PMCR1, 0xC023);
    c.spend(5);
    CHECK_EQ(c.get32(PMCTR1L), 12350u);
    // The second one, in 24ths of a cycle of the bus.
    c.set16(PMCR2, 0xC000 | 0x100 | 0x23);
    c.spend(100);
    CHECK_EQ(c.get32(PMCTR2L), 1200u);
    // Something that nobody counts here.
    LogOfChip log;
    c.set16(PMCR2, 0xC000 | 0x08);
    c.spend(100);
    CHECK_EQ(c.get32(PMCTR2L), 1200u);
    CHECK_EQ(log.with("PMCR2"), 1u);
}

TEST_CASE(clocks) {
    LogOfChip log;
    Rig c;
    CHECK_EQ(c.get16(FRQCR), 0x0E0Au);                             // 200, 100 and 50 MHz, both oscillators on
    c.set16(FRQCR, 0x0E0A);
    CHECK_EQ(log.with("FRQCR"), 0u);
    c.set16(FRQCR, 0x0E13);
    c.set16(FRQCR, 0x0E13);
    CHECK_EQ(c.get16(FRQCR), 0x0E13u);
    CHECK_EQ(log.with("FRQCR"), 1u);
    c.set8(STBCR, 0x03);                                           // what the console has no use for
    CHECK_EQ(log.with("STBCR"), 0u);
    c.set8(STBCR, 0x04);
    c.set8(STBCR, 0x84);
    CHECK_EQ(log.with("STBCR"), 2u);
}

TEST_CASE(accepted_and_said_once) {
    LogOfChip log;
    Rig c;
    c.set32(BCR1, 0x123);
    c.set32(BCR1, 0x124);
    CHECK_EQ(c.get32(BCR1), 0x124u);
    CHECK_EQ(log.with("BCR1"), 1u);
    c.set16(BBRA, 0x14);                                           // a breakpoint
    CHECK_EQ(log.with("BBRA"), 1u);
    CHECK_EQ(c.get8(RCR2), 0x09u);
    c.set8(SCSSR1, 0);                                             // the port without queues is always ready to send
    CHECK_EQ(c.get8(SCSSR1), 0x84u);
    c.set32(0xFF940190, 0);                                        // a mode of the memory chips: the address says it
    CHECK_EQ(log.with("FF940190"), 0u);
}

TEST_CASE(addresses_where_nothing_is) {
    LogOfChip log;
    system::OnChipSettings s;
    s.report_limit = 5;
    Rig c(s);
    for (unsigned i = 0; i < 3; ++i) CHECK_EQ(c.get32(0xFF300000), 0u);
    CHECK_EQ(log.with("FF300000"), 1u);
    c.set32(0xFF300000, 7);                                        // read and written are two things
    CHECK_EQ(log.with("FF300000"), 2u);
    CHECK_EQ(c.get16(TCR + 2), 0u);                                // behind a register that is narrower
    CHECK_EQ(log.with("FFD80012"), 1u);
    c.set32(SAR, 0x0C001000);
    CHECK_EQ(c.get32(SAR + 0x100), 0u);                            // and not the register 256 bytes before it
    for (uint32_t i = 0; i < 100; ++i) c.get32(0xFF300100 + 4 * i);
    CHECK_EQ(log.lines.size(), size_t(5));                         // so many, and the last one says that there are more
    CHECK_EQ(log.with("too many"), 1u);
}

TEST_CASE(seen_through_the_other_window) {
    Rig c;
    c.set32(0x1F000020, 0x44);
    CHECK_EQ(c.get32(TRA), 0x44u);
    CHECK_EQ(c.get32(0x1F000030), 0x040205C1u);
}

TEST_MAIN_BEGIN
    RUN(what_happened);
    RUN(cache_control);
    RUN(store_queues);
    RUN(versions_and_translation);
    RUN(the_cable);
    RUN(two_pins_that_are_tied_together);
    RUN(refreshing_memory);
    RUN(counters_for_measuring);
    RUN(clocks);
    RUN(accepted_and_said_once);
    RUN(addresses_where_nothing_is);
    RUN(seen_through_the_other_window);
TEST_MAIN_END
