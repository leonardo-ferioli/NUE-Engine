// The pipelines as a program sees them: when registers, flags, Q and P are there, who waits for them, what a branch and the two halves of a pair see of each other, and how many cycles a program takes.
//
// The latencies are ps2tek's ("VU Pipelining"). What the tests of a console and of Play! already show is in test_records.cpp and test_programs.cpp; here every latency is walked over cycle by cycle, and the cases between.
#include "unit_support.hpp"

#include "nue_legacy/ps2/vu/timing.hpp"

#include <algorithm>
#include <functional>
#include <utility>

using namespace vu_test;
namespace vu = nue::legacy::ps2::vu;

// A pair takes a cycle; a program ends when what it began has arrived
TEST_CASE(cycles_of_a_program) {
    const auto cycles = [](const std::function<void(Program&)>& write, unsigned number = 1) {
        Unit u(number);
        Program p;
        write(p);
        return u.run(p);
    };
    CHECK_EQ(cycles([](Program& p) { p.end(); }), 2u);
    CHECK_EQ(cycles([](Program& p) { p.nops(10); p.end(); }), 12u);
    CHECK_EQ(cycles([](Program& p) { p(IADDIU(1, 0, 1)); p.end(); }), 3u);
    CHECK_EQ(cycles([](Program& p) { p(ADD(xyzw, 1, 2, 3)); p.end(); }), 4u);                          // there at 4
    CHECK_EQ(cycles([](Program& p) { p(NOP | E_BIT); p(ADD(xyzw, 1, 2, 3)); }), 5u);                   // begun at 1, there at 5
    CHECK_EQ(cycles([](Program& p) { p(NOP | E_BIT); p(ADDA(xyzw, 2, 3)); }), 5u);
    CHECK_EQ(cycles([](Program& p) { p(NOP | E_BIT); p(LQ(xyzw, 1, 0, 0)); }), 5u);
    CHECK_EQ(cycles([](Program& p) { p(DIV(0, lane_w, 0, lane_w)); p.end(); }), 7u);
    CHECK_EQ(cycles([](Program& p) { p(NOP | E_BIT); p(RSQRT(0, lane_w, 0, lane_w)); }), 14u);
    CHECK_EQ(cycles([](Program& p) { p(EATAN(0, lane_w)); p.end(); }), 54u);
    CHECK_EQ(cycles([](Program& p) { p(DIV(0, lane_w, 0, lane_w)); p(WAITQ); p.end(); }), 10u);        // 0, 7, 8, 9
}

// Each lane by itself: whoever reads one that was written up to three cycles before waits until the fourth
TEST_CASE(registers_are_waited_for_lane_by_lane) {
    struct Reader { const char* name; UpperWord upper; LowerWord lower; };
    const Dest lanes[4] = {x, y, z, w};
    const Field fields[4] = {lane_x, lane_y, lane_z, lane_w};
    for (unsigned written = 0; written < 4; ++written) {
        for (unsigned read = 0; read < 4; ++read) {
            const Reader readers[] = {
                {"a sum's first operand", ADD(lanes[read], 5, 1, 2), LNOP}, {"a sum's second operand", ADD(lanes[read], 5, 2, 1), LNOP}, {"one lane", ADDbc(xyzw, 5, 2, 1, fields[read]), LNOP},
                {"a product to the accumulator", MULAi(lanes[read], 1), LNOP}, {"a conversion", FTOI4(lanes[read], 5, 1), LNOP}, {"MAX", MAXi(lanes[read], 5, 1), LNOP}, {"SQ", NOP, SQ(lanes[read], 1, 0, 0)},
                {"MOVE", NOP, MOVE(lanes[read], 5, 1)}, {"MR32", NOP, MR32(lanes[(read + 3) & 3], 5, 1)}, {"MTIR", NOP, MTIR(5, 1, fields[read])}, {"DIV's divisor", NOP, DIV(0, lane_w, 1, fields[read])},
                {"DIV's dividend", NOP, DIV(1, fields[read], 0, lane_w)}, {"ESIN", NOP, ESIN(1, fields[read])}, {"RINIT", NOP, RINIT(1, fields[read])},
            };
            for (const Reader& reader : readers) {
                for (unsigned between = 0; between < 5; ++between) {
                    for (const bool loaded : {false, true}) {
                        Unit u;
                        Program p;
                        if (loaded) p(LQ(lanes[written], 1, 0, 0));
                        else p(ADDi(lanes[written], 1, 3));
                        p.nops(between);
                        p(reader.upper, reader.lower);
                        p.nops(60);
                        p.end();
                        const unsigned wait = read == written && between < 3 ? 3 - between : 0;
                        EXPECT(u.run(p), 1 + between + 1 + 60 + 2 + wait, std::string(reader.name) + ", lanes " + std::to_string(written) + " and " + std::to_string(read) + ", " + std::to_string(between) + " pairs between");
                    }
                }
            }
        }
    }
}

TEST_CASE(what_nobody_waits_for) {
    const struct { const char* name; UpperWord first_upper; LowerWord first; UpperWord upper; LowerWord lower; } cases[] = {
        {"vf0", ADD(xyzw, 0, 1, 1), LNOP, ADD(xyzw, 2, 0, 0), SQ(xyzw, 0, 0, 0)}, {"the accumulator", MULA(xyzw, 1, 1), LNOP, MADD(xyzw, 2, 1, 1), LNOP}, {"R", NOP, RINIT(1, lane_x), NOP, RGET(xyzw, 2)},
        {"Q", NOP, DIV(0, lane_w, 0, lane_w), MULq(xyzw, 2, 1), LNOP}, {"P", NOP, ESADD(1), NOP, MFP(xyzw, 2)}, {"a calculated integer register", NOP, IADDIU(1, 0, 5), NOP, LQ(xyzw, 2, 0, 1)},
        {"a register that counts", NOP, LQI(x, 3, 1), NOP, SQI(x, 4, 1)}, {"an integer register from a lane", NOP, MTIR(1, 2, lane_x), NOP, IADD(2, 1, 1)}, {"the other lanes of a load", NOP, LQ(xy, 1, 0, 0), ADDi(zw, 2, 1), LNOP},
        {"a register that is written again", ADD(xyzw, 1, 2, 3), LNOP, ADD(xyzw, 1, 2, 3), LNOP},
    };
    for (const auto& c : cases) {
        Unit u;
        Program p;
        p(c.first_upper, c.first);
        p(c.upper, c.lower);
        p.nops(60);
        p.end();
        EXPECT(u.run(p), 64, c.name);
    }
}

// A loaded integer register is waited for by everybody who reads it
TEST_CASE(loaded_integer_registers) {
    const auto out = [](Program& p) { const int l = p.label(); p(IBEQ(2, 1, l)); p.mark(l); };
    const struct { const char* name; std::function<void(Program&)> read; } readers[] = {
        {"IADDIU", [](Program& p) { p(IADDIU(3, 1, 1)); }}, {"IAND", [](Program& p) { p(IAND(3, 2, 1)); }}, {"the base of LQ", [](Program& p) { p(LQ(xyzw, 3, 0, 1)); }},
        {"the base of SQI", [](Program& p) { p(SQI(xyzw, 3, 1)); }}, {"what ISW stores", [](Program& p) { p(ISW(x, 1, 0, 2)); }}, {"MFIR", [](Program& p) { p(MFIR(xyzw, 3, 1)); }}, {"FMAND", [](Program& p) { p(FMAND(3, 1)); }},
        {"XGKICK", [](Program& p) { p(XGKICK(1)); }}, {"a branch", out},
    };
    for (const auto& reader : readers) {
        for (const bool by_register : {false, true}) {
            for (unsigned between = 0; between < 4; ++between) {
                Unit u;
                u.vu.kick = [](uint32_t) {};
                u.vi(2) = 1;                                     // the branch is not taken
                Program p;
                p(by_register ? ILWR(x, 1, 0) : ILW(x, 1, 0, 0));
                p.nops(between);
                reader.read(p);
                p.nops(20);
                p.end();
                EXPECT(u.run(p), 1 + between + 1 + 20 + 2 + (between < 3 ? 3 - between : 0), std::string(reader.name) + ", " + std::to_string(between) + " pairs between");
            }
        }
    }
}

// MAC, status and clip flags: old until the third cycle, new from the fourth on, for whoever asks
TEST_CASE(flags_come_after_four_cycles) {
    for (unsigned after = 1; after < 8; ++after) {
        const bool there = after >= 4;
        const struct { const char* name; UpperWord upper; LowerWord lower, ask; int result; uint32_t before, wanted; } cases[] = {
            {"MAC of a sum", SUB(xyzw, 0, 2, 1), LNOP, FMOR(3, 0), 3, 0x1234, 0x00F0}, {"status of a sum", SUB(xyzw, 0, 2, 1), LNOP, FSOR(3, 0), 3, 0xD7E, 0xDF2}, {"status, compared", SUB(xyzw, 0, 2, 1), LNOP, FSEQ(3, 0xDF2), 3, 0, 1},
            {"MAC of a product to the accumulator", MULA(xw, 0, 1), LNOP, FMAND(3, 4), 3, 0x1234, 0x0008}, {"CLIP", CLIP(1, 0), LNOP, FCGET(3), 3, 0x456, 0x595}, {"CLIP, asked for a bit", CLIP(1, 0), LNOP, FCAND(0x001), 1, 0, 1},
            {"FCSET", NOP, FCSET(0x000777), FCGET(3), 3, 0x456, 0x777}, {"FSSET", NOP, FSSET(0x280), FSOR(3, 0), 3, 0xD7E, 0x2BE},
        };
        for (const auto& c : cases) {
            Unit u;
            VuRegisters& r = u.vu.registers;
            r.mac = 0x1234;
            r.status = 0xD7E;
            r.clip = 0x123456;
            u.vf(1) = same(kTwo);
            u.vi(4) = 0xFFFF;
            Program p;
            p(c.upper, c.lower);
            p.nops(after - 1);
            p(c.ask);
            p.end();
            u.run(p);
            EXPECT(c.result == 1 ? u.vi(1) : u.vi(3), there ? c.wanted : c.before, std::string(c.name) + ", " + std::to_string(after) + " cycles later");
        }
    }
}

// Five sums on their way, and each FMAND sees the one four cycles before it. A wait in the middle moves what is seen, by the cycle and not by the instruction
TEST_CASE(every_sum_has_its_turn) {
    for (const bool wait : {false, true}) {
        Unit u;
        Program p;
        // Sums with a result of their own sign in one lane each: MAC 0x80, 0x40, 0x20, 0x10
        const Dest lanes[4] = {x, y, z, w};
        for (int n = 0; n < 4; ++n) p(ADDi(lanes[n], 0, 1));     // 0 .. 3
        if (wait) p(ITOF0(xyzw, 6, 6), LQ(xyzw, 5, 0, 0));       // 4
        else p(NOP);
        if (wait) p(ITOF0(xyzw, 7, 5), FMOR(2, 0));              // 5 waits until 8
        else p(FMOR(2, 0));                                      // 5
        p(FMOR(3, 0));
        p(FMOR(4, 0));
        p(FMOR(5, 0));
        p.end();
        u.vf(1) = same(kMinus1);
        u.run(p);
        CHECK_EQ(u.vi(2), wait ? 0x10 : 0x40);
        CHECK_EQ(u.vi(3), wait ? 0x10 : 0x20);
        CHECK_EQ(u.vi(4), 0x10);
        CHECK_EQ(u.vi(5), 0x10);
        CHECK_EQ(u.vu.registers.status & 0x3CF, 0x82u);
    }
}

// The bits of status that stay: FSSET takes its place among the sums; of a sum in the same pair, only the bits that do not stay are left. The divider's come with Q
TEST_CASE(status_that_is_set) {
    const auto status = [](const std::function<void(Program&)>& write) {
        Unit u;
        u.vf(1) = same(kMinus1);
        u.vu.registers.status = 0xFC0;
        Program p;
        write(p);
        p.end();
        u.run(p);
        return u.vu.registers.status;
    };
    CHECK_EQ(status([](Program& p) { p(ADDi(x, 0, 1)); p(FSSET(0)); }), 0x002u);
    CHECK_EQ(status([](Program& p) { p(FSSET(0)); p(ADDi(x, 0, 1)); }), 0x082u);
    CHECK_EQ(status([](Program& p) { p(ADDi(x, 0, 1), FSSET(0)); }), 0x002u);
    CHECK_EQ(status([](Program& p) { p(ADDi(x, 0, 1), FSSET(0xC40)); }), 0xC42u);
    // 1 / 0 at 0 arrives at 7. FSSET at 1 arrives at 5, before it; at 4, after it
    CHECK_EQ(status([](Program& p) { p(DIV(0, lane_w, 0, lane_x)); p(FSSET(0)); }), 0x820u);
    CHECK_EQ(status([](Program& p) { p(DIV(0, lane_w, 0, lane_x)); p.nops(3); p(FSSET(0)); }), 0x020u);
    CHECK_EQ(status([](Program& p) { p(DIV(0, lane_w, 0, lane_x)); p.nops(3); p(FSSET(0x400)); }), 0x420u);
    // A division that goes well takes its two bits back, and leaves those that stay
    CHECK_EQ(status([](Program& p) { p(FSSET(0)); p.nops(4); p(DIV(0, lane_w, 0, lane_x)); p(DIV(0, lane_w, 0, lane_w)); }), 0x800u);
    CHECK_EQ(status([](Program& p) { p(FSSET(0)); p.nops(4); p(DIV(0, lane_x, 0, lane_x)); p(SQRT(1, lane_x)); }), 0x410u);
    // Read a cycle before the quotient is there, and with it
    for (unsigned between = 5; between < 8; ++between) {
        Unit u;
        Program p;
        p(DIV(0, lane_w, 0, lane_x));
        p.nops(between);
        p(FSOR(3, 0));
        p.end();
        u.run(p);
        CHECK_EQ(u.vi(3), between >= 6 ? 0x820 : 0);
    }
}

// Of two instructions for the clip flags in one pair CLIP stays; the next CLIP moves what FCSET has set
TEST_CASE(clip_flags_that_are_set) {
    Unit u;
    u.vf(1) = same(kTwo);
    Program p;
    p(FCSET(0x00000F));
    p(CLIP(1, 0));
    p.end();
    u.run(p);
    CHECK_EQ(u.vu.registers.clip, 0x3D5u);
    Program q;
    q(CLIP(1, 0), FCSET(0xFFFFFF));
    q.end();
    u.run(q);
    CHECK_EQ(u.vu.registers.clip, 0x00F555u);
}

// Q and P: old until the last cycle before, and nobody waits but those who are meant to
TEST_CASE(quotients_and_elementary_functions_arrive) {
    struct Source { const char* name; LowerWord begin; unsigned cycles; bool q; };
    const Source sources[] = {
        {"DIV", DIV(1, lane_x, 2, lane_x), 7, true}, {"SQRT", SQRT(2, lane_x), 7, true}, {"RSQRT", RSQRT(1, lane_x, 2, lane_x), 13, true}, {"EATAN", EATAN(1, lane_x), 54, false}, {"EATANxy", EATANxy(1), 54, false},
        {"EATANxz", EATANxz(1), 54, false}, {"EEXP", EEXP(1, lane_x), 44, false}, {"ELENG", ELENG(1), 18, false}, {"ERCPR", ERCPR(1, lane_x), 12, false}, {"ERLENG", ERLENG(1), 24, false}, {"ERSADD", ERSADD(1), 18, false},
        {"ERSQRT", ERSQRT(1, lane_x), 18, false}, {"ESADD", ESADD(1), 11, false}, {"ESIN", ESIN(1, lane_x), 29, false}, {"ESQRT", ESQRT(1, lane_x), 12, false}, {"ESUM", ESUM(1), 12, false},
    };
    for (const Source& s : sources) {
        Unit u;
        u.vf(1) = same(kTwo);
        u.vf(2) = same(kFour);
        const auto read = [&](Program& p) { if (s.q) p(MULq(x, 3, 4)); else p(MFP(x, 3)); };
        const auto old = [&] { u.vu.registers.q.u32 = u.vu.registers.p.u32 = k64; u.vf(4) = same(kOne); };
        Program whole;
        whole(s.begin);
        whole(s.q ? WAITQ : WAITP);
        read(whole);
        whole.end();
        old();
        // The pair after WAITQ begins a cycle after the quotient is there; the one after WAITP together with it
        EXPECT(u.run(whole), (s.q ? s.cycles + 1 : s.cycles) + vu::kRegisterCycles, std::string(s.name) + " and a wait");
        const uint32_t result = s.q ? u.vu.registers.q.u32 : u.vu.registers.p.u32;
        CHECK(result != k64);
        EXPECT(u.vf(3).u32[0], result, std::string(s.name) + " after a wait");
        for (unsigned after = 1; after < s.cycles + 3; ++after) {
            Program p;
            p(s.begin);
            p.nops(after - 1);
            read(p);
            p.end();
            old();
            u.run(p);
            EXPECT(u.vf(3).u32[0], after >= s.cycles ? result : k64, std::string(s.name) + ", read after " + std::to_string(after));
            EXPECT(s.q ? u.vu.registers.q.u32 : u.vu.registers.p.u32, result, std::string(s.name) + " at the end of the program");
        }
        // Another one of its kind begins when this one is over, a P a cycle earlier; the first result is there when it is
        Program two;
        two(s.begin);
        two(s.q ? SQRT(2, lane_y) : ESUM(2));
        read(two);
        two.end();
        old();
        const unsigned second = s.q ? s.cycles : s.cycles - 1;
        EXPECT(u.run(two), second + (s.q ? 7 : 12), std::string(s.name) + " and another one");
        EXPECT(u.vf(3).u32[0], result, std::string(s.name) + ", read while the next one runs");
        // One of the other kind does not wait
        Program both;
        both(s.begin);
        both(s.q ? ESUM(2) : SQRT(2, lane_y));
        both.end();
        EXPECT(u.run(both), std::max(s.cycles, 1u + (s.q ? 12 : 7)), std::string(s.name) + " beside the other unit");
    }
}

// Two halves of a pair: both read before either writes, and of two results for one register the upper one stays, whatever its lanes
TEST_CASE(both_halves_with_one_register) {
    Unit u;
    const Vec4 a = floats(1, 2, 3, 4), b = floats(10, 20, 30, 40), sum = floats(11, 22, 33, 44);
    const auto reset = [&] { u.vf(1) = a; u.vf(2) = b; u.vf(3) = same(kEight); u.vi(5) = 9; for (uint32_t q = 0; q < 16; ++q) u.set_quad(q, same(q)); };
    reset();
    Program p;
    p(ADD(xyzw, 1, 1, 2), SQ(xyzw, 1, 4, 0));                    // stores the old vf1
    p(ADD(xyzw, 3, 2, 1), LQ(xyzw, 2, 4, 0));                    // adds the old vf2
    p(ADD(xy, 2, 1, 3), MR32(xyzw, 4, 2));                       // turns the old vf2
    p.end();
    u.run(p);
    EXPECT_VECTOR(u.vf(1), sum, "the sum");
    EXPECT_VECTOR(u.quad(4), a, "what is stored beside it");
    EXPECT_VECTOR(u.vf(3), floats(21, 42, 63, 84), "a sum beside a load of its operand");
    EXPECT_VECTOR(u.vf(4), floats(2, 3, 4, 1), "MR32 of a register that the upper half writes");
    EXPECT_VECTOR(u.vf(2), floats(32, 64, 3, 4), "the sum over the load");
    reset();
    Program q;
    q(ADD(x, 3, 1, 2), LQI(xyzw, 3, 5));                         // vf3 is the upper half's, all of it; vi5 counts
    q(ADD(x, 6, 6, 2), MTIR(6, 6, lane_x));
    q(ADD(w, 4, 1, 2), MFIR(xyz, 4, 5));
    q.end();
    u.vf(4) = same(0);
    u.vf(6) = same(0x3F801234);
    u.run(q);
    EXPECT_VECTOR(u.vf(3), bits(bits_of(11.0f), kEight, kEight, kEight), "a sum of one lane and a load of four");
    CHECK_EQ(u.vi(5), 10);
    CHECK_EQ(u.vi(6), 0x1234);
    EXPECT_VECTOR(u.vf(4), bits(0, 0, 0, bits_of(44.0f)), "a sum and MFIR");
}

// I: loaded by the pair that has the number, for the pairs after it
TEST_CASE(the_immediate_is_for_the_next_pair) {
    Unit u;
    Program p;
    p.loi(2.0f, ADDi(x, 1, 0));
    p.loi(3.0f, ADDi(y, 1, 0));
    p(ADDi(z, 1, 0));
    p(MAXi(w, 1, 0));
    p.end();
    u.vu.registers.i.f32 = 1.0f;
    u.run(p);
    EXPECT_VECTOR(u.vf(1), floats(1, 2, 3, 3), "vf1");
    CHECK_EQ(u.vu.registers.i.u32, 0x40400000u);
}

// What a branch sees of a register that was calculated just before it
TEST_CASE(branches_and_the_register_before_them) {
    // vi1 is 10 at the start. Each program ends with a branch if vi1 is what `sees` says; vi2 tells
    const auto taken = [](uint16_t sees, const std::function<void(Program&)>& write) {
        Unit u;
        u.vi(1) = 10;
        u.vi(3) = sees;
        u.vf(1) = same(77);
        u.set_quad(0, same(55));
        Program p;
        const int out = p.label();
        write(p);
        p(IBEQ(1, 3, out));
        p(NOP);
        p(IADDIU(2, 0, 1));
        p.mark(out);
        p.end();
        u.run(p);
        return u.vi(2) == 0;
    };
    const auto sees = [&](uint16_t value, const char* what, const std::function<void(Program&)>& write) {
        EXPECT(taken(value, write), 1, what);
        EXPECT(taken(uint16_t(value + 1), write), 0, what);
        EXPECT(taken(uint16_t(value - 1), write), 0, what);
    };
    sees(10, "a sum directly before", [](Program& p) { p(IADDIU(1, 1, 1)); });
    sees(11, "a pair between", [](Program& p) { p(IADDIU(1, 1, 1)); p(NOP); });
    sees(10, "a move from a lane", [](Program& p) { p(MTIR(1, 1, lane_x)); });
    sees(10, "XITOP", [](Program& p) { p(XITOP(1)); });
    sees(10, "a load that counts", [](Program& p) { p(LQI(x, 5, 1)); });
    sees(10, "a store that counts", [](Program& p) { p(SQD(x, 5, 1)); });
    // Written again and again without a pause: the value from before the first of them, but no more than four back
    sees(10, "two in a row", [](Program& p) { p(IADDIU(1, 1, 1)); p(IADDIU(1, 1, 1)); });
    sees(10, "four in a row", [](Program& p) { for (int n = 0; n < 4; ++n) p(IADDIU(1, 1, 1)); });
    sees(12, "six in a row", [](Program& p) { for (int n = 0; n < 6; ++n) p(IADDIU(1, 1, 1)); });
    sees(11, "two with a pause between", [](Program& p) { p(IADDIU(1, 1, 1)); p(NOP); p(IADDIU(1, 1, 1)); });
    sees(11, "two with another register between", [](Program& p) { p(IADDIU(1, 1, 1)); p(IADDIU(4, 1, 1)); p(IADDIU(1, 1, 1)); });
    // What comes from a flag or from memory is seen at once
    sees(0, "FMAND", [](Program& p) { p(FMAND(1, 0)); });
    sees(0, "FCGET", [](Program& p) { p(FCGET(1)); });
    sees(55, "ILW, which the branch waits for", [](Program& p) { p(ILW(x, 1, 0, 0)); });
    // JR sees the new value (that a branch which waits does so too is in test_programs.cpp)
    Unit u;
    Program p;
    p(IADDIU(4, 0, 5));
    p(JR(4));
    p(NOP);
    p(IADDIU(2, 0, 1));
    p.end();
    p.end();
    CHECK_EQ(u.run(p), 6u);                                      // 0, 1, 2, and from pair 5 to the second end
    CHECK_EQ(u.vi(2), 0);
}

// E: one more pair, wherever it is; and where MSCNT goes on
TEST_CASE(the_end_of_a_program) {
    const auto run = [](const std::function<void(Program&)>& write, uint32_t start = 0) {
        Unit u;
        Program p;
        write(p);
        u.load(p, start);
        u.vu.run(start);
        return std::pair<uint32_t, uint32_t>(u.vi(1), u.vu.next());
    };
    const auto count = [](Program& p, uint32_t bits = 0) { p(NOP | bits, IADDIU(1, 1, 1)); };
    using Result = std::pair<uint32_t, uint32_t>;
    CHECK(run([&](Program& p) { count(p); count(p, E_BIT); count(p); count(p); }) == Result(3, 0x18));
    CHECK(run([&](Program& p) { count(p); count(p, E_BIT); count(p); count(p); }, 0x120) == Result(3, 0x138));
    // On a branch: its slot, and the next program begins at its target
    CHECK(run([&](Program& p) { const int beyond = p.label(); p(NOP | E_BIT, B(beyond)); count(p); count(p); count(p); p.mark(beyond); count(p); }) == Result(1, 0x20));
    // In the slot of a branch: one pair at the target, or behind the slot when the branch was not taken
    CHECK(run([&](Program& p) { const int beyond = p.label(); p(B(beyond)); count(p, E_BIT); count(p); count(p); p.mark(beyond); count(p); count(p); }) == Result(2, 0x28));
    CHECK(run([&](Program& p) { const int beyond = p.label(); p(IBNE(0, 0, beyond)); count(p, E_BIT); count(p); count(p); p.mark(beyond); count(p); }) == Result(2, 0x18));
    // After the last byte of the memory comes the first
    Unit u;
    Program p;
    p.nops(1);
    p(NOP | E_BIT, IADDIU(1, 1, 1));
    u.load(p, 0x3FF0);
    Program q;
    q(IADDIU(1, 1, 1));
    u.load(q, 0);
    u.vu.run(0x3FF0);
    CHECK_EQ(u.vi(1), 2);
    CHECK_EQ(u.vu.next(), 8u);
}

// XGKICK: the packet begins with the pair after it, and one packet at a time. A quadword takes two cycles
TEST_CASE(packets_one_after_the_other) {
    Unit u;
    const auto tag = [](uint32_t loops, unsigned form, unsigned registers, bool last) { return bits(loops | (last ? 0x8000u : 0u), form << 26 | registers << 28, 0, 0); };
    struct Kick { uint32_t quadword; Vec4 first, data; };
    std::vector<Kick> kicks;
    u.vu.kick = [&](uint32_t q) { kicks.push_back({q, u.quad(q), u.quad(q + 1)}); };
    u.set_quad(0x10, tag(1, 0, 3, true));                        // 4 quadwords, 8 cycles
    u.set_quad(0x20, tag(5, 1, 3, false));                       // REGLIST: 1 + 8
    u.set_quad(0x29, tag(7, 2, 0, true));                        // IMAGE: 1 + 7. Together 17 quadwords, 34 cycles
    u.vi(1) = 0x10;
    u.vi(2) = 0x20;
    u.vf(1) = same(kTwo);
    u.vf(2) = same(kFour);
    {
        Program p;
        p(XGKICK(1));                                            // 0: gone at 8
        p(SQ(xyzw, 1, 1, 1));                                    // part of the packet
        p(SQ(xyzw, 2, 1, 1));                                    // not any more, for this layer sends it at once
        p.nops(60);
        p.end();
        CHECK_EQ(u.run(p), 65u);                                 // nobody waits for the last packet
        CHECK_EQ(kicks.size(), size_t(1));
        CHECK(kicks.at(0).quadword == 0x10 && equal(kicks.at(0).data, same(kTwo)));
        CHECK(equal(u.quad(0x11), same(kFour)));
    }
    // The second one in the middle of the first: the pair after it waits until 8, and its packet runs until 8 + 34
    const auto second_after = [&](unsigned between, unsigned third_after) {
        kicks.clear();
        Program p;
        p(XGKICK(1));
        p.nops(between);
        p(XGKICK(2));
        p.nops(third_after);
        p(XGKICK(1));
        p.nops(60);
        p.end();
        const uint32_t cycles = u.run(p);
        CHECK_EQ(kicks.size(), size_t(3));
        CHECK(kicks.at(0).quadword == 0x10 && kicks.at(1).quadword == 0x20 && kicks.at(2).quadword == 0x10);
        return cycles;
    };
    CHECK_EQ(second_after(0, 50), 1u + 1 + 50 + 1 + 60 + 2 + 6); // at 1; the next pair at 8, not at 2
    CHECK_EQ(second_after(6, 50), 1u + 6 + 1 + 50 + 1 + 60 + 2); // at 7: the next one would have been at 8 anyway
    CHECK_EQ(second_after(9, 50), 1u + 9 + 1 + 50 + 1 + 60 + 2);
    // The third at 8 + 1 while the second runs until 42; the pair after it begins then, not at 10
    CHECK_EQ(second_after(0, 1), 1u + 1 + 1 + 1 + 60 + 2 + 6 + 32);
    // In the last pair of the program; and directly before the end, which is a pair that can still store
    kicks.clear();
    Program p;
    p(NOP | E_BIT);
    p(XGKICK(1));
    u.run(p);
    CHECK_EQ(kicks.size(), size_t(1));
    // The length of packets by their tags: registers from 0 for 16, forms, several tags, and no end
    const vu::DataMemory memory = {u.data.data(), 0x400, nullptr};
    const auto length = [&](const Vec4& t) { u.set_quad(0x30, t); return vu::packet_quadwords(memory, 0x30); };
    CHECK_EQ(length(tag(0, 0, 1, true)), 1u);
    CHECK_EQ(length(tag(3, 0, 0, true)), 49u);
    CHECK_EQ(length(tag(3, 1, 5, true)), 9u);
    CHECK_EQ(length(tag(4, 1, 5, true)), 11u);
    CHECK_EQ(length(tag(9, 2, 5, true)), 10u);
    CHECK_EQ(length(tag(9, 3, 5, true)), 10u);
    CHECK_EQ(length(tag(0x7FFF, 0, 0, true)), 0x400u);
    CHECK_EQ(vu::packet_quadwords(memory, 0x20), 17u);
    u.set_quad(0x3FF, tag(1, 0, 1, true));                       // over the end of the memory
    CHECK_EQ(vu::packet_quadwords(memory, 0x3FF), 2u);
    std::fill(u.data.begin(), u.data.end(), uint8_t(0));
    CHECK_EQ(vu::packet_quadwords(memory, 0), 0x400u);
}

TEST_MAIN_BEGIN
RUN(cycles_of_a_program);
RUN(registers_are_waited_for_lane_by_lane);
RUN(what_nobody_waits_for);
RUN(loaded_integer_registers);
RUN(flags_come_after_four_cycles);
RUN(every_sum_has_its_turn);
RUN(status_that_is_set);
RUN(clip_flags_that_are_set);
RUN(quotients_and_elementary_functions_arrive);
RUN(both_halves_with_one_register);
RUN(the_immediate_is_for_the_next_pair);
RUN(branches_and_the_register_before_them);
RUN(the_end_of_a_program);
RUN(packets_one_after_the_other);
TEST_MAIN_END
