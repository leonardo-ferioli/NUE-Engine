// The two halves of the console's interrupts together: Interrupts over a part of the test in Holly's place and the real devices on the chip. Lines are raised by their numbers here; that a device raises its own is
// tested with that device. Codes are those of KallistiOS (arch/irq.h), and so are the places of the levels.
#include "onchip_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
namespace sh = nue::legacy::sh;

namespace {

struct Source { unsigned line; uint32_t levels; unsigned shift; uint32_t code; };
// In the order in which the hardware serves them at the same level.
constexpr Source kSources[] = {
    {kDma0, IPRC, 8, 0x640}, {kDma1, IPRC, 8, 0x660}, {kDma2, IPRC, 8, 0x680}, {kDma3, IPRC, 8, 0x6A0},
    {kTimer0, IPRA, 12, 0x400}, {kTimer1, IPRA, 8, 0x420}, {kTimer2, IPRA, 4, 0x440},
    {kSerialError, IPRC, 4, 0x700}, {kSerialReceive, IPRC, 4, 0x720}, {kSerialSend, IPRC, 4, 0x760},
    {kWatchdog, IPRB, 12, 0x560},
};

}  // namespace

TEST_CASE(each_line_has_its_level_and_code) {
    for (const Source& s : kSources) {
        Rig c;
        c.bus.raise(s.line);
        CHECK_EQ(c.pending().level, 0u);                           // level 0 keeps it quiet
        for (unsigned level = 1; level < 16; ++level) {
            c.set16(s.levels, level << s.shift);
            const sh::Interrupt i = c.pending();
            CHECK_EQ(i.level, level);
            CHECK_EQ(i.code, s.code);
            CHECK_EQ(i.source, s.line);
        }
        c.set16(s.levels, 0xFFFF & ~(0xFu << s.shift));            // the levels of its neighbours are not its own
        CHECK_EQ(c.pending().level, 0u);
        c.set16(s.levels, 0xFFFF);
        c.bus.lower(s.line);
        CHECK_EQ(c.pending().level, 0u);
    }
}

TEST_CASE(the_higher_level_first) {
    Rig c;
    for (const Source& s : kSources) c.bus.raise(s.line);
    c.set16(IPRA, 0x3570);
    c.set16(IPRB, 0x4000);
    c.set16(IPRC, 0x0260);
    std::vector<uint32_t> order;
    for (sh::Interrupt i = c.pending(); i.level; i = c.pending()) {
        order.push_back(i.code);
        c.bus.lower(i.source);
    }
    CHECK(order == std::vector<uint32_t>({0x440, 0x700, 0x720, 0x760, 0x420, 0x560, 0x400, 0x640, 0x660, 0x680, 0x6A0}));
}

TEST_CASE(at_the_same_level_as_the_hardware_has_it) {
    Rig c;
    for (const Source& s : kSources) c.bus.raise(s.line);
    c.set16(IPRA, 0x9999);
    c.set16(IPRB, 0x9990);
    c.set16(IPRC, 0x9999);
    for (const Source& s : kSources) {
        CHECK_EQ(c.pending().source, s.line);
        CHECK_EQ(c.pending().level, 9u);
        c.bus.lower(s.line);
    }
    CHECK_EQ(c.pending().level, 0u);
}

TEST_CASE(against_holly) {
    Rig c;
    c.holly.waiting = {4, 0x360, unsigned(kGdRom)};
    CHECK_EQ(c.pending().code, 0x360u);
    c.bus.raise(kTimer0);
    c.set16(IPRA, 0x3000);
    CHECK_EQ(c.pending().code, 0x360u);
    c.set16(IPRA, 0x4000);                                         // the same: the wires from outside go first
    CHECK_EQ(c.pending().code, 0x360u);
    c.set16(IPRA, 0x5000);
    CHECK_EQ(c.pending().code, 0x400u);
    c.holly.waiting = {6, 0x320, unsigned(kVBlankIn)};
    CHECK_EQ(c.pending().code, 0x320u);
    c.holly.waiting = {};
    CHECK_EQ(c.pending().code, 0x400u);
}

TEST_CASE(lines_go_where_they_belong) {
    Rig c;
    for (unsigned line : {unsigned(kRenderDoneVideo), unsigned(kGdRom), unsigned(kErrorG2), 95u}) {
        c.bus.raise(line);
        c.bus.lower(line);
    }
    c.bus.raise(kTimer0);
    c.bus.lower(kWatchdog);
    CHECK(c.holly.raised == std::vector<unsigned>({0, 32, 79, 95}));
    CHECK(c.holly.lowered == c.holly.raised);
}

TEST_CASE(a_write_that_opens_a_line) {
    // It waits already when the program gives it a level: the code that runs has to come back and take it.
    Rig c;
    c.bus.raise(kTimer1);
    c.bus.wanted_attention();
    c.set16(IPRB, 0xF000);                                         // of another
    CHECK(!c.bus.wanted_attention());
    c.set16(IPRA, 0x0200);
    CHECK(c.bus.wanted_attention());
    CHECK_EQ(c.pending().level, 2u);
    c.set16(IPRA, 0);
    CHECK(!c.bus.wanted_attention());
}

TEST_CASE(taken) {
    Rig c;
    c.bus.raise(kTimer2);
    c.set16(IPRA, 0x0010);
    const sh::Interrupt i = c.pending();
    c.interrupts.accepted(0, i);
    CHECK_EQ(c.get32(INTEVT), 0x440u);
    CHECK_EQ(c.pending().code, 0x440u);                            // the device still wants it: its flag is up
    c.interrupts.accepted(0, {6, 0x320, unsigned(kVBlankIn)});
    CHECK_EQ(c.get32(INTEVT), 0x320u);
    CHECK(c.holly.taken == std::vector<unsigned>(1, kVBlankIn));
}

TEST_CASE(what_else_there_is) {
    LogOfChip log;
    Rig c;
    c.set16(ICR, 0x0300);
    CHECK_EQ(c.get16(ICR), 0x0300u);
    CHECK_EQ(log.with("ICR"), 0u);
    c.set16(ICR, 0x0080);
    CHECK_EQ(log.with("ICR"), 1u);
    c.bus.raise(120);                                              // a line of the chip that no device has
    c.set16(IPRA, 0xFFFF);
    c.set16(IPRB, 0xFFFF);
    c.set16(IPRC, 0xFFFF);
    CHECK_EQ(c.pending().level, 0u);
    CHECK_EQ(c.get16(IPRB), 0xFFF0u);                              // four bits of it are nobody's
}

TEST_MAIN_BEGIN
    RUN(each_line_has_its_level_and_code);
    RUN(the_higher_level_first);
    RUN(at_the_same_level_as_the_hardware_has_it);
    RUN(against_holly);
    RUN(lines_go_where_they_belong);
    RUN(a_write_that_opens_a_line);
    RUN(taken);
    RUN(what_else_there_is);
TEST_MAIN_END
