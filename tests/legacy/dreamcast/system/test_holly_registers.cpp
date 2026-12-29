// The registers that programs only look at, the bits that each of the others keeps, and what is said about one that nobody knows. The values are those that emulators of the console and the libraries for it agree on.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

TEST_CASE(what_programs_ask) {
    Rig rig;
    CHECK_EQ(rig.get(0x689C), 0x0Bu);                              // the revision: from 2 on, libraries ask the fourth port as well
    CHECK_EQ(rig.get(0x688C), 0u);                                 // nothing waits in a queue
    CHECK_EQ(rig.get(0x6880), 8u);                                 // and the tile accelerator's has room
    CHECK_EQ(rig.get(0x7880), 0x12u);
    CHECK_EQ(rig.get(0x74B0), 0x04u);
    CHECK_EQ(rig.get(0x6884), 0u);
    CHECK_EQ(rig.get(0x6888), 0u);
    CHECK_EQ(rig.get(0x6800), 0x10000000u);
    CHECK_EQ(rig.get(0x6C80), 0x3A980000u);
    CHECK_EQ(rig.get(0x6CE8), 1u);
    system::HollySettings s;
    s.system_mode = 0x0C;
    s.revision = 0x0A;
    Rig other(s);
    CHECK_EQ(other.get(0x74B0), 0x0Cu);
    CHECK_EQ(other.get(0x689C), 0x0Au);
}

TEST_CASE(what_they_keep) {
    Rig rig;
    struct Row { uint32_t address, kept; };
    static constexpr Row rows[] = {{0x6800, 0x13FFFFE0}, {0x6804, 0x00FFFFE0}, {0x6810, 0x0FFFFFE0}, {0x6814, 0x0FFFFFE0}, {0x6818, 1}, {0x681C, 1}, {0x6884, 1}, {0x6888, 1}, {0x6940, 0x3FFFFF}, {0x6944, 0xF},
        {0x6C04, 0x1FFFFFE0}, {0x6C80, 0xFFFF130F}, {0x7404, 0x1FFFFFE0}, {0x7408, 0x01FFFFFF}, {0x7800, 0x1FFFFFE0}, {0x7828, 0x81FFFFE0}, {0x7850, 7}, {0x786C, 1}, {0x7C00, 0x1FFFFFE0}, {0x7C08, 0x00FFFFE0}};
    for (const Row& row : rows) {
        rig.set(row.address, 0xFFFFFFFF);
        CHECK_EQ(rig.get(row.address), row.kept);
    }
    rig.holly.reset();
    CHECK_EQ(rig.get(0x6C04), 0u);
    CHECK_EQ(rig.get(0x6810), 0x08000000u);
    CHECK_EQ(rig.get(0x689C), 0x0Bu);
}

TEST_CASE(the_way_of_textures) {
    Rig rig;
    CHECK(!rig.holly.texture_in_frame_order(0) && !rig.holly.texture_in_frame_order(1));
    rig.set(0x6888, 1);
    CHECK(!rig.holly.texture_in_frame_order(0) && rig.holly.texture_in_frame_order(1));
    rig.set(0x6884, 1);
    rig.set(0x6888, 0);
    CHECK(rig.holly.texture_in_frame_order(0) && !rig.holly.texture_in_frame_order(1));
}

TEST_CASE(narrow_accesses) {
    Rig rig;
    rig.set(0x6C04, 0x0C123440);
    CHECK_EQ(rig.holly.read(0x005F6C04, 1), uint64_t(0x40));
    CHECK_EQ(rig.holly.read(0x005F6C05, 1), uint64_t(0x34));
    CHECK_EQ(rig.holly.read(0x005F6C06, 2), uint64_t(0x0C12));
    rig.holly.write(0x005F6C06, 0xFFFF0C34, 2);
    CHECK_EQ(rig.get(0x6C04), 0x0C343440u);
    rig.holly.raise(kVBlankIn);
    rig.holly.raise(kSortDmaDone);
    rig.holly.write(0x005F6902, 0xFF, 1);                          // bits 16 to 23: the lower ones are not written, so they are not cleared
    CHECK_EQ(rig.get(0x6900), 1u << 3);
}

TEST_CASE(only_to_be_read) {
    Rig rig;
    LogOfHolly log;
    rig.set(0x689C, 0);
    rig.set(0x689C, 0);
    CHECK_EQ(rig.get(0x689C), 0x0Bu);
    CHECK_EQ(log.with("SB_SBREV"), 1u);
}

TEST_CASE(nobody_knows_it) {
    Rig rig;
    LogOfHolly log;
    for (int i = 0; i < 3; ++i) CHECK_EQ(rig.get(0x68F0), 0u);
    CHECK_EQ(log.with("005F68F0"), 1u);
    for (int i = 0; i < 3; ++i) rig.set(0x68F0, 7);
    CHECK_EQ(log.with("005F68F0"), 2u);                            // reads and writes are two things
    CHECK_EQ(rig.get(0x68F0), 0u);
    CHECK_EQ(rig.get(0x7018), 0u);
    CHECK_EQ(log.with("disc drive"), 1u);
    rig.set(0x7480, 0x1234);                                       // known, and without effect: said once as well
    rig.set(0x7480, 0x0234);
    CHECK_EQ(rig.get(0x7480), 0x0234u);
    CHECK_EQ(log.with("SB_G1RRC"), 1u);
}

TEST_CASE(a_reset) {
    Rig rig;
    unsigned resets = 0;
    rig.set(0x6890, 0x7611);                                       // nobody does it: no more than a line in the log
    rig.holly.on_reset([&] { ++resets; });
    rig.set(0x6890, 1);
    CHECK_EQ(resets, 0u);
    rig.set(0x6890, 0x7611);
    CHECK_EQ(resets, 1u);
    CHECK_EQ(rig.get(0x6890), 0u);
}

TEST_MAIN_BEGIN
RUN(what_programs_ask);
RUN(what_they_keep);
RUN(the_way_of_textures);
RUN(narrow_accesses);
RUN(only_to_be_read);
RUN(nobody_knows_it);
RUN(a_reset);
TEST_MAIN_END
