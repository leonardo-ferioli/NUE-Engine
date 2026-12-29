// Events, masks and levels. Which bit an event has, which level a mask belongs to and what the processor is told are the numbers of KallistiOS (dc/asic.h, arch/irq.h): written out here, not taken from the module.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using nue::legacy::sh::Interrupt;

namespace {

constexpr uint32_t kNormal = 0x6900, kExternal = 0x6904, kErrors = 0x6908;
struct Level { uint32_t masks; unsigned level; uint32_t code; };
constexpr Level kLevels[] = {{0x6910, 2, 0x3A0}, {0x6920, 4, 0x360}, {0x6930, 6, 0x320}};

bool is(const Interrupt& i, unsigned level, uint32_t code, unsigned source) { return i.level == level && i.code == code && i.source == source; }

}  // namespace

TEST_CASE(each_event_at_each_level) {
    std::vector<unsigned> lines;
    for (unsigned line = 0; line < 22; ++line) lines.push_back(line);
    for (unsigned line = 32; line < 36; ++line) lines.push_back(line);
    for (unsigned line = 64; line < 96; ++line) if (line != 64 + 29 && line != 64 + 30) lines.push_back(line);
    for (unsigned line : lines) {
        Rig rig;
        const uint32_t status = kNormal + 4 * (line / 32), bit = 1u << line % 32;
        rig.holly.raise(line);
        CHECK_EQ(rig.get(status) & 0x3FFFFFFFu, bit & 0x3FFFFFFFu);
        CHECK_EQ(rig.holly.pending().level, 0u);                   // nobody asked for it
        for (const Level& level : kLevels) {
            rig.set(level.masks + 4 * (line / 32), bit);
            CHECK(is(rig.holly.pending(), level.level, level.code, line));
            rig.set(level.masks + 4 * (line / 32), ~bit);          // all the others
            CHECK_EQ(rig.holly.pending().level, 0u);
            rig.set(level.masks + 4 * (line / 32), 0);
            rig.set(level.masks + 4 * ((line / 32 + 1) % 3), bit);                          // the same bit of another register
            CHECK_EQ(rig.holly.pending().level, 0u);
            rig.set(level.masks + 4 * ((line / 32 + 1) % 3), 0);
        }
    }
}

TEST_CASE(masked_at_one_level_and_open_at_another) {
    Rig rig;
    rig.set(0x6910, 1u << kVBlankIn);
    rig.set(0x6920, 1u << kMapleDmaDone);
    rig.set(0x6934, 1u << 1);
    rig.holly.raise(kVBlankIn);
    CHECK(is(rig.holly.pending(), 2, 0x3A0, kVBlankIn));
    rig.holly.raise(kMapleDmaDone);
    CHECK(is(rig.holly.pending(), 4, 0x360, kMapleDmaDone));       // the most urgent one
    rig.holly.raise(kAica);
    CHECK(is(rig.holly.pending(), 6, 0x320, kAica));
    rig.set(0x6934, 0);                                            // closed again: the others are as they were
    CHECK(is(rig.holly.pending(), 4, 0x360, kMapleDmaDone));
    rig.set(0x6930, 1u << kVBlankIn);                              // one event at two levels asks with the higher one
    CHECK(is(rig.holly.pending(), 6, 0x320, kVBlankIn));
    rig.set(kNormal, 1u << kVBlankIn);
    CHECK(is(rig.holly.pending(), 4, 0x360, kMapleDmaDone));
    rig.set(kNormal, 1u << kMapleDmaDone);
    CHECK_EQ(rig.holly.pending().level, 0u);
}

TEST_CASE(what_clears_what) {
    Rig rig;
    for (unsigned line : {unsigned(kVBlankIn), unsigned(kVBlankOut), unsigned(kCh2DmaDone)}) rig.holly.raise(line);
    CHECK_EQ(rig.get(kNormal), 1u << 3 | 1u << 4 | 1u << 19);
    rig.set(kNormal, 1u << 4 | 1u << 7);
    CHECK_EQ(rig.get(kNormal), 1u << 3 | 1u << 19);                // only what was written, and only what was there
    rig.set(kNormal, 0);
    CHECK_EQ(rig.get(kNormal), 1u << 3 | 1u << 19);
    rig.holly.lower(kVBlankIn);                                    // an event is a moment: nobody takes it back
    CHECK_EQ(rig.get(kNormal), 1u << 3 | 1u << 19);
    rig.holly.raise(kVBlankIn);                                    // twice is once
    rig.set(kNormal, 0xFFFFFFFF);
    CHECK_EQ(rig.get(kNormal), 0u);

    rig.holly.raise(kErrorTaObjects);
    rig.holly.raise(kErrorG2);
    CHECK_EQ(rig.get(kErrors), 1u << 3 | 1u << 15);
    rig.holly.lower(kErrorG2);
    rig.set(kErrors, 1u << 3);
    CHECK_EQ(rig.get(kErrors), 1u << 15);
}

TEST_CASE(external_lines_stay_up) {
    Rig rig;
    rig.set(0x6924, 0xF);
    rig.holly.raise(kGdRom);
    rig.holly.raise(kModem);
    CHECK_EQ(rig.get(kExternal), 1u | 1u << 2);
    CHECK(is(rig.holly.pending(), 4, 0x360, kGdRom));
    rig.set(kExternal, 0xFFFFFFFF);                                // the program cannot end them here
    CHECK_EQ(rig.get(kExternal), 1u | 1u << 2);
    CHECK(is(rig.holly.pending(), 4, 0x360, kGdRom));
    rig.holly.accepted(rig.holly.pending());                       // nor does the processor by taking the interrupt
    CHECK(is(rig.holly.pending(), 4, 0x360, kGdRom));
    rig.holly.lower(kGdRom);
    CHECK_EQ(rig.get(kExternal), 1u << 2);
    CHECK(is(rig.holly.pending(), 4, 0x360, kModem));
    rig.holly.lower(kModem);
    CHECK_EQ(rig.holly.pending().level, 0u);
}

// Bits 30 and 31 of the normal status say that there is something in one of the other two.
TEST_CASE(the_sum_of_the_other_two) {
    Rig rig;
    rig.holly.raise(kHBlank);
    CHECK_EQ(rig.get(kNormal), 1u << 5);
    rig.holly.raise(kExpansion);
    CHECK_EQ(rig.get(kNormal), 1u << 30 | 1u << 5);
    rig.holly.raise(kErrorTaParameters);
    CHECK_EQ(rig.get(kNormal), 1u << 31 | 1u << 30 | 1u << 5);
    rig.set(kNormal, 0xFFFFFFFF);
    CHECK_EQ(rig.get(kNormal), 1u << 31 | 1u << 30);
    rig.holly.lower(kExpansion);
    CHECK_EQ(rig.get(kNormal), 1u << 31);
    rig.set(kErrors, 1u << 2);
    CHECK_EQ(rig.get(kNormal), 0u);
    rig.set(0x6930, 0xFFFFFFFF);                                   // and a mask has no such bits
    CHECK_EQ(rig.get(0x6930), 0x003FFFFFu);
    rig.set(0x6934, 0xFFFFFFFF);
    CHECK_EQ(rig.get(0x6934), 0xFu);
}

// A mask that opens something that waits has to bring the running code back; one that opens nothing must not.
TEST_CASE(a_mask_asks_for_attention) {
    Rig rig;
    uint64_t now = 0, deadline = 1000;
    rig.bus.clock().follow(&now, &deadline);
    rig.holly.raise(kVBlankIn);
    rig.set(0x6930, 1u << kVBlankOut);
    CHECK_EQ(deadline, uint64_t(1000));
    rig.set(0x6920, 1u << kVBlankIn);
    CHECK_EQ(deadline, uint64_t(0));
    rig.bus.clock().follow(nullptr, nullptr);
}

TEST_CASE(lines_that_are_not_ours) {
    Rig rig;
    for (uint32_t mask : {0x6930u, 0x6934u, 0x6938u}) rig.set(mask, 0xFFFFFFFF);
    for (unsigned line : {25u, 40u, 93u, unsigned(kTimer0), unsigned(kDma2)}) rig.holly.raise(line);
    CHECK_EQ(rig.holly.pending().level, 0u);
    CHECK_EQ(rig.get(kNormal), 0u);
    LogOfHolly log;
    rig.holly.raise(kErrorTaParameters);                           // an error is written to the log, once
    rig.set(kErrors, 0xFFFFFFFF);
    rig.holly.raise(kErrorTaParameters);
    CHECK_EQ(log.with("SB_ISTERR"), 1u);
}

TEST_MAIN_BEGIN
RUN(each_event_at_each_level);
RUN(masked_at_one_level_and_open_at_another);
RUN(what_clears_what);
RUN(external_lines_stay_up);
RUN(the_sum_of_the_other_two);
RUN(a_mask_asks_for_attention);
RUN(lines_that_are_not_ours);
TEST_MAIN_END
