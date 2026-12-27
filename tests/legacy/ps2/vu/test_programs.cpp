// Programs that depend on the pipelines, each the heart of something that a game does: Play!'s tests of its vector units.
//
// Ported from tools/VuTest/{Add,Branch,DynamicStall,DynamicStall2,FdivEfuMix,Flags,Flags2,Flags3,Flags4,IntBranchDelay,IntBranchDelay2,IntBranchDelay3,MinMax,MinMaxFlags,Stall,Stall2,Stall3,Stall4,Stall5,Stall6,
// TriAce}Test.cpp of https://github.com/jpd002/Play-, commit fcca0c4ad8dc6cbc4f182194a067247a9c564f7c. BSD-2-Clause, copyright (c) 2006-2026 Jean-Philip Desjardins: src/legacy/ps2/vu/licenses/jpd002__Play-.txt.
// The programs, their registers and what must come out are Play!'s; that some of them also say how many cycles they take is new.
#include "unit_support.hpp"

using namespace vu_test;

TEST_CASE(adds_the_immediate) {
    Unit u;
    Program p;
    p.loi(2048.0f);
    p(ADDi(xyzw, 2, 1));
    p.end();
    u.vf(1) = floats(-128, -96, 96, 128);
    u.run(p);
    EXPECT_VECTOR(u.vf(2), floats(1920, 1952, 2144, 2176), "vf2");
}

// A conditional branch in the slot of another branch: one instruction at the first target, then the second target or on
TEST_CASE(branch_in_the_slot_of_a_branch) {
    Unit u;
    Program p;
    const int first = p.label(), second = p.label();
    p(B(first));
    p(IBEQ(2, 0, second));
    const uint32_t beside = p.bytes();
    p(NOP);
    p.end();
    p.mark(first);
    const uint32_t at_first = p.bytes();
    p(IADDIU(8, 0, 1));
    p.end();
    p.mark(second);
    const uint32_t at_second = p.bytes();
    p(IADDIU(9, 0, 1));
    p.end();
    u.load(p);
    for (const uint32_t start : {0u, beside, at_first, at_second}) u.vu.run(start);
    for (const uint16_t value : {uint16_t(0), uint16_t(1)}) {
        u.vi(2) = value;
        u.vi(8) = u.vi(9) = 0;
        u.vu.run(0);
        CHECK_EQ(u.vi(8), 1);
        CHECK_EQ(u.vi(9), value == 0 ? 1 : 0);
    }
}

// A loop whose first round does not wait and whose second one does: Q is there in time in both
TEST_CASE(a_loop_that_waits_from_the_second_round_on) {
    Unit u;
    Program p;
    const int again = p.label();
    p(MADDbc(xyzw, 10, 8, 0, lane_w), DIV(0, lane_w, 19, lane_w));       // 0
    p.nops(3);
    p.mark(again);
    p(CLIP(10, 10));                                                     // 4; the second time 12, and it waits until 14
    p.nops(2);
    p(MULq(w, 21, 0));                                                   // 7, 17
    p(IADDIU(1, 1, 1));
    p(DIV(0, lane_w, 20, lane_w));                                       // 9: there at 16
    p(MADDbc(xyzw, 10, 8, 0, lane_w), IBNE(1, 2, again));
    p(SQ(xyzw, 21, -1, 1));
    p.end();
    u.vf(19) = same(kTwo);
    u.vf(20) = same(kFour);
    u.vi(1) = 0;
    u.vi(2) = 2;
    u.run(p);
    CHECK_EQ(u.vi(2), 2);
    CHECK_EQ(u.quad(0).u32[3], kHalf);
    CHECK_EQ(u.quad(1).u32[3], kQuarter);
}

TEST_CASE(flags_of_two_sums_four_cycles_back) {
    Unit u;
    Program p;
    const int out = p.label();
    p(SUB(xyzw, 0, 21, 13));                                             // 0
    p(NOP);
    p(ADDbc(x, 27, 27, 27, lane_z));
    p(ADDbc(x, 26, 26, 26, lane_z));                                     // 3
    p(SUB(xyzw, 0, 21, 13), FMAND(11, 10));                              // 4: the flags of 0
    p(IBEQ(1, 0, out));
    p(NOP);
    p(SUB(xyz, 0, 27, 26), FMAND(12, 10));                               // 7: nothing to wait for any more, and the flags of 3
    p(IBEQ(1, 0, out));
    p(NOP);
    p.mark(out);
    p.end();
    u.vf(13) = same(kFour);
    u.vf(21) = same(kTwo);
    u.vi(1) = 1;
    u.vi(10) = 0xFF;
    u.run(p);
    CHECK_EQ(u.vi(11), 0xF0);
    CHECK_EQ(u.vi(12), 0x08);
    CHECK_EQ(u.cycles, 12u);
}

// WAITP waits so long that the division is over as well
TEST_CASE(a_division_beside_an_elementary_function) {
    Unit u;
    Program p;
    const int first = p.label(), second = p.label();
    p(ERLENG(27));
    p(DIV(15, lane_x, 27, lane_z));
    p(IBNE(0, 1, first));
    p(NOP);
    p(IBEQ(0, 0, second));
    p(WAITP);
    p.mark(first);
    p(NOP);
    p.mark(second);
    p(MULq(w, 1, 0));
    p.end();
    u.vf(15) = same(kOne);
    u.vf(27) = bits(0, 0, kTwo, kOne);
    u.run(p);
    CHECK_EQ(u.vu.registers.p.u32, kHalf);
    CHECK_EQ(u.vu.registers.q.u32, kHalf);
    CHECK_EQ(u.vf(1).u32[3], kHalf);
}

TEST_CASE(status_of_a_sum_past_a_conversion) {
    Unit u;
    Program p;
    p(SUBbc(w, 0, 2, 1, lane_x));                                        // 0
    p(ITOF0(yw, 3, 21));
    p(MULAbc(xyzw, 20, 15, lane_w));                                     // 2
    p(MADDbc(xyzw, 17, 17, 15, lane_y));
    p(NOP);
    p(FSAND(13, 0xF));                                                   // 5: 2 is not seen before 6
    p.end();
    u.vf(20) = same(kOne);
    u.vf(15).u32[3] = kOne;
    u.run(p);
    EXPECT_VECTOR(u.vu.registers.acc, same(kOne), "ACC");
    CHECK_EQ(u.vi(13), 1);
}

TEST_CASE(flags_of_a_cross_product_among_five_sums) {
    Unit u;
    Program p;
    p(OPMULA(19, 29));
    p(OPMSUB(19, 29, 19));                                               // 1
    p(MULAbc(xyzw, 4, 20, lane_w));
    p(MADDAbc(xyzw, 1, 20, lane_x));
    p(MADDAbc(xyzw, 2, 20, lane_y));
    p(MADDbc(xyzw, 25, 3, 20, lane_z), FMAND(11, 12));                   // 5
    p.end();
    u.vf(1).u32[0] = u.vf(2).u32[1] = u.vf(3).u32[2] = u.vf(4).u32[3] = kOne;
    u.vf(20) = same(kTwo);
    u.vi(12) = 0xFF;
    u.run(p);
    EXPECT_VECTOR(u.vf(19), same(0), "vf19");
    EXPECT_VECTOR(u.vf(25), same(kTwo), "vf25");
    EXPECT_VECTOR(u.vu.registers.acc, bits(kTwo, kTwo, 0, kTwo), "ACC");
    CHECK_EQ(u.vi(11), 0xE);
}

TEST_CASE(flags_between_many_sums) {
    Unit u;
    Program p;
    for (int n = 0; n < 6; ++n) p(ADDi(xyzw, 0, 0));
    p(FMAND(9, 7));
    for (int n = 0; n < 6; ++n) p(ADDi(xyzw, 0, 0));
    p(OPMULA(6, 23));
    p(OPMSUB(1, 23, 6));
    p.nops(10);
    p(FMAND(10, 7));
    for (int n = 0; n < 10; ++n) p(ADDi(xyzw, 0, 0));
    p.end();
    u.vf(1) = same(kTwo);
    u.vf(6) = bits(kOne, kOne, 0, kOne);
    u.vf(23) = bits(0, kMinus1, 0, kOne);
    u.vi(7) = 0xFFFF;
    u.run(p);
    EXPECT_VECTOR(u.vu.registers.acc, bits(0, 0, kMinus1, 0), "ACC");
    EXPECT_VECTOR(u.vf(1), bits(0, 0, kMinus1, kTwo), "vf1");            // w stays
    CHECK_EQ(u.vi(9), 0x0E);
    CHECK_EQ(u.vi(10), 0x2C);
}

// The bits of status that stay come late as well
TEST_CASE(status_that_stays_is_late_too) {
    Unit u;
    Program p;
    p(SUB(w, 0, 0, 2));
    p(ADDbc(w, 0, 2, 0, lane_x));
    p(MULAbc(xyz, 9, 2, lane_w));
    p(MADDbc(xyz, 3, 8, 0, lane_w));                                     // -1: the sign is seen two cycles after the FSAND
    p(SUB(xyz, 16, 13, 12));
    p(SUB(xyz, 17, 14, 13), FSAND(1, 0x80));
    p.end();
    u.vf(8) = same(kMinus1);
    u.run(p);
    CHECK_EQ(u.vi(1), 0);
    CHECK_EQ(u.vu.registers.status & 0x80, 0x80u);
}

// The branch waits for its upper half, and so sees the new value of vi1
TEST_CASE(a_branch_that_waits_sees_the_new_register) {
    Unit u;
    Program p;
    const int same_ = p.label(), out = p.label();
    p(LQ(xyz, 2, 0, 5));                                                 // 0
    p(LQ(xyz, 3, 1, 5));
    p(ISUBIU(1, 1, 1));                                                  // 2
    p(ITOF12(xyz, 2, 2), IBEQ(1, 0, same_));                             // 3 waits until 4
    p(ITOF12(xyz, 3, 3));
    p(IADDIU(2, 0, 0));
    p(IBEQ(0, 0, out));
    p(NOP);
    p.mark(same_);
    p(IADDIU(2, 0, 1));
    p.mark(out);
    p.end();
    u.vi(1) = 1;
    u.run(p);
    CHECK_EQ(u.vi(1), 0);
    CHECK_EQ(u.vi(2), 1);
}

TEST_CASE(a_branch_directly_after_a_load_that_counts) {
    Unit u;
    Program p;
    const int differ = p.label(), out = p.label();
    p(LQI(xyzw, 31, 3));
    p(LQI(xyzw, 30, 3));
    p(IBNE(3, 2, differ));                                               // vi3 is 6 by now, but not for the branch
    p(NOP);
    p(IADDIU(1, 0, 0));
    p(IBEQ(0, 0, out));
    p(NOP);
    p.mark(differ);
    p(IADDIU(1, 0, 1));
    p.mark(out);
    p.end();
    u.vi(2) = 6;
    u.vi(3) = 4;
    u.run(p);
    CHECK_EQ(u.vi(1), 1);
    CHECK_EQ(u.vi(2), 6);
    CHECK_EQ(u.vi(3), 6);
}

// Count down and look, three times: each branch sees the number before the count in front of it, also when that count stands in the slot of the branch before
TEST_CASE(branches_between_counts) {
    Unit u;
    Program p;
    const int first = p.label(), second = p.label(), third = p.label(), out = p.label();
    p(ISUBIU(10, 10, 1));
    p(IBEQ(0, 10, first));
    p(ISUBIU(10, 10, 1));
    p(IBEQ(0, 10, second));
    p(ISUBIU(10, 10, 1));
    p(IBEQ(0, 10, third));
    p(ISUBIU(10, 10, 1));
    p(B(out));
    p(IADDIU(6, 0, 0x00));
    p.mark(first);
    p(B(out));
    p(IADDIU(6, 0, 0x0F));
    p.mark(second);
    p(B(out));
    p(IADDIU(6, 0, 0xF0));
    p.mark(third);
    p(B(out));
    p(IADDIU(6, 0, 0xFF));
    p.mark(out);
    p.end();
    const uint16_t wanted[4] = {0x0F, 0xF0, 0xFF, 0};
    for (uint16_t n = 0; n < 4; ++n) {
        u.vi(10) = n;
        u.run(p);
        CHECK_EQ(u.vi(6), wanted[n]);
    }
}

// MINI and MAX compare bits: numbers too small to calculate with are kept, and are more than zero
TEST_CASE(minimum_and_maximum) {
    Unit u;
    Program p;
    p(MINI(xyzw, 16, 1, 2));
    p(MAX(xyzw, 17, 1, 3));
    p(MINI(xyzw, 18, 1, 4));
    p(MAX(xyzw, 19, 5, 1));
    p(MAXbc(xyzw, 20, 1, 0, lane_x));
    p.end();
    const Vec4 v = bits(kOne, kMinus8, k64, 0x80);
    u.vf(1) = v;
    u.vf(2) = same(kEight);
    u.vf(3) = same(kMinus1);
    u.vf(4) = same(kLargest);
    u.vf(5) = same(kLowest);
    u.run(p);
    EXPECT_VECTOR(u.vf(16), bits(kOne, kMinus8, kEight, 0x80), "MINI with 8");
    EXPECT_VECTOR(u.vf(17), bits(kOne, kMinus1, k64, 0x80), "MAX with -1");
    EXPECT_VECTOR(u.vf(18), v, "MINI with the largest number");
    EXPECT_VECTOR(u.vf(19), v, "MAX with the lowest number");
    EXPECT_VECTOR(u.vf(20), bits(kOne, 0, k64, 0x80), "MAX with 0");
}

TEST_CASE(minimum_leaves_the_flags) {
    Unit u;
    Program p;
    p(ADDbc(x, 0, 0, 0, lane_z), IADDIU(1, 0, 0x7FFF));
    for (int n = 0; n < 5; ++n) p(MINI(yzw, 3, 1, 2));
    p(MINI(yzw, 3, 1, 2), FMAND(2, 1));
    p.end();
    u.run(p);
    CHECK_EQ(u.vi(2), 0x8);
}

// Three vectors through a matrix, each divided by its length: the second DIV waits for a product, and all three quotients are still read in their turn
TEST_CASE(a_wait_that_moves_everything_and_harms_nothing) {
    Unit u;
    Program p;
    p(MULAbc(xyzw, 1, 10, lane_x), DIV(0, lane_w, 9, lane_w));           // 0
    p(MADDAbc(xyzw, 2, 10, lane_y));
    p(MADDAbc(xyzw, 3, 10, lane_z));
    p(MADDbc(xyzw, 10, 5, 10, lane_w));                                  // 3: vf10 is there at 7
    p(MULAbc(xyzw, 1, 11, lane_x), DIV(0, lane_w, 10, lane_w));          // 4 waits until 7
    p(MADDAbc(xyzw, 2, 11, lane_y));
    p(MADDAbc(xyzw, 3, 11, lane_z));
    p(MADDbc(xyzw, 11, 5, 11, lane_w));
    p.nops(2);
    p(MULq(xyz, 12, 9));
    p(MULq(xyz, 9, 10), DIV(0, lane_w, 11, lane_w));
    p(NOP);
    p(MULq(xyz, 11, 11), WAITQ);
    p.end();
    u.vf(1).u32[0] = u.vf(2).u32[1] = u.vf(3).u32[2] = u.vf(5).u32[3] = kOne;
    u.vf(9) = same(kTwo);
    u.vf(10) = same(kFour);
    u.vf(11) = same(kEight);
    u.run(p);
    EXPECT_VECTOR(u.vf(12), bits(kOne, kOne, kOne, 0), "2 * 1/2");
    EXPECT_VECTOR(u.vf(9), bits(kOne, kOne, kOne, kTwo), "4 * 1/4");
    EXPECT_VECTOR(u.vf(11), bits(kOne, kOne, kOne, kEight), "8 * 1/8");
}

// A wait brings the clip flags closer
TEST_CASE(clip_flags_after_a_wait) {
    Unit u;
    Program p;
    p(LQ(xyzw, 20, 0xE, 6));                                             // 0
    p(CLIP(25, 0), IADDIU(6, 6, 1));                                     // 1: seen at 5
    p(FTOI4(xyzw, 15, 15), LQ(y, 12, 0xD, 0));
    p(ITOF12(xyzw, 20, 20), SQ(xyzw, 24, 1, 10));                        // 3 waits until 4
    p(FCAND(0x3F));                                                      // 5
    p.end();
    u.vf(25) = bits(kTwo, kTwo, kTwo, kOne);
    u.run(p);
    CHECK_EQ(u.vi(1), 1);
}

TEST_CASE(clip_flags_after_a_move_that_waits) {
    Unit u;
    Program p;
    p(CLIP(18, 0), MFIR(x, 1, 10));
    p(CLIP(19, 0), IADDIU(15, 0, 0xBEF));
    p(MTIR(10, 1, lane_x));                                              // 2 waits until 4
    p(FCGET(10));                                                        // 5: both
    p.end();
    u.vf(18) = bits(kTwo, kMinus1, kTwo, kOne);
    u.vf(19) = bits(kMinus1, kTwo, kMinus1, kOne);
    u.run(p);
    CHECK_EQ(u.vi(10), 0x444);
}

TEST_CASE(clip_flags_after_a_wait_between_branches) {
    Unit u;
    Program p;
    const int out = p.label();
    p(SUB(xy, 19, 1, 23));                                               // 0
    p(CLIP(2, 0), IBEQ(15, 0, out));
    p(CLIP(15, 0), IADDIU(3, 0, 0x3F));                                  // 2: seen at 6
    p(MTIR(10, 19, lane_x));                                             // 3 waits until 4
    p(B(out));
    p(FCGET(10));                                                        // 6
    p.mark(out);
    p.end();
    u.vi(15) = 0xFFFF;
    u.vf(2) = bits(kTwo, kMinus1, kTwo, kOne);
    u.vf(15) = bits(kMinus1, kTwo, kMinus1, kOne);
    u.run(p);
    CHECK_EQ(u.vi(10), 0x444);
}

// The instruction that waits is the one that reads Q
TEST_CASE(quotient_after_a_wait) {
    Unit u;
    Program p;
    p(DIV(0, lane_w, 16, lane_w));                                       // 0: there at 7
    p.nops(2);
    p(MAX(w, 16, 0, 0));                                                 // 3
    p(MULq(xyzw, 16, 16));                                               // 4 waits until 7
    p.end();
    u.vf(16) = bits(kEight, kFour, kTwo, kTwo);
    u.run(p);
    EXPECT_VECTOR(u.vf(16), bits(kFour, kTwo, kOne, kHalf), "vf16");
}

// A branch waits for an integer register that is loaded, and then sees the one that was calculated in between
TEST_CASE(a_branch_waits_for_a_loaded_register) {
    Unit u;
    Program p;
    const int same_ = p.label(), out = p.label();
    p(ILW(x, 1, 0, 5));
    p(IADDIU(2, 0, 0x22));
    p(IBEQ(2, 1, same_));
    p(NOP);
    p(IADDIU(3, 0, 0));
    p(IBEQ(0, 0, out));
    p(NOP);
    p.mark(same_);
    p(IADDIU(3, 0, 1));
    p.mark(out);
    p.end();
    u.set_quad(0x10, bits(0x22, 0, 0, 0));
    u.vi(5) = 0x10;
    u.run(p);
    CHECK_EQ(u.vi(1), 0x22);
    CHECK_EQ(u.vi(2), 0x22);
    CHECK_EQ(u.vi(3), 1);
}

// Data that a game unpacks with its floating point, and that comes out wrong when one bit does. Each pair calculates with the I of the pair before it
TEST_CASE(unpacks_data_to_the_last_bit) {
    Unit u;
    Program p;
    p.loi(0x42FECCCDu);
    p.loi(0x42546666u, MULi(x, 2, 1));
    p.loi(0x43D80D3Eu, ADDi(x, 3, 2));
    p.loi(0xC7F079B3u, MULi(y, 2, 1));
    p.loi(0x43A0DA10u, ADDi(y, 3, 2));
    p.loi(0x43A02666u, MULi(z, 2, 1));
    p.loi(0x43546E14u, ADDi(z, 3, 2));
    p.loi(0x42F23333u, MULi(w, 2, 1));
    p.loi(0x3DD3DD98u, ADDi(w, 3, 2));
    p.end();
    u.vf(1) = bits(0xB063B75B, 0x8701CE82, 0x46FCC888, 0x793CC535);
    u.run(p);
    EXPECT_VECTOR(u.vf(3), bits(0x42546666, 0xC7F079B3, 0x4B1ED5E7, 0x7D1CA47B), "vf3");
}

TEST_MAIN_BEGIN
RUN(adds_the_immediate);
RUN(branch_in_the_slot_of_a_branch);
RUN(a_loop_that_waits_from_the_second_round_on);
RUN(flags_of_two_sums_four_cycles_back);
RUN(a_division_beside_an_elementary_function);
RUN(status_of_a_sum_past_a_conversion);
RUN(flags_of_a_cross_product_among_five_sums);
RUN(flags_between_many_sums);
RUN(status_that_stays_is_late_too);
RUN(a_branch_that_waits_sees_the_new_register);
RUN(a_branch_directly_after_a_load_that_counts);
RUN(branches_between_counts);
RUN(minimum_and_maximum);
RUN(minimum_leaves_the_flags);
RUN(a_wait_that_moves_everything_and_harms_nothing);
RUN(clip_flags_after_a_wait);
RUN(clip_flags_after_a_move_that_waits);
RUN(clip_flags_after_a_wait_between_branches);
RUN(quotient_after_a_wait);
RUN(a_branch_waits_for_a_loaded_register);
RUN(unpacks_data_to_the_last_bit);
TEST_MAIN_END
