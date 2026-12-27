// The unit as the rest of the console uses it: its programs and their translations, code that changes, the registers it shares with the Emotion Engine, the window of unit 0 on unit 1, programs that are stopped or never
// end.
#include "unit_support.hpp"

#include "nue_legacy/mips/module.hpp"

#include <cstdlib>

using namespace vu_test;
namespace mips = nue::legacy::mips;
using nue::legacy::ps2::EeContext;

namespace {

Program add_to_vi1(uint32_t n, unsigned before = 0) {
    Program p;
    p.nops(before);
    p(IADDIU(1, 1, n));
    p.end();
    return p;
}

unsigned g_native_runs = 0;
uint32_t native(VectorUnit& unit) {
    ++g_native_runs;
    unit.registers.vi[1] = 0x7777;
    unit.set_next(0x1230);
    return unit.limit() + 1;
}

VectorUnit::Native native_for(const Unit& u, uint32_t start, uint32_t begin, uint32_t bytes) { return {start, begin, bytes, mips::code_hash(u.code.data() + begin, bytes), native}; }

}  // namespace

TEST_CASE(translations_stand_for_their_programs) {
    Unit u;
    Program p = add_to_vi1(3);
    u.load(p, 0x40);
    const VectorUnit::Native natives[] = {native_for(u, 0x40, 0x40, p.bytes()), {0x80, 0x40, 8, 1, native}, {0x48, 0x3FF8, 0x10, 0, native}};
    CHECK_EQ(u.vu.run(0x40), 3u);                                // nobody has given one yet
    CHECK_EQ(u.vi(1), 3);
    u.vu.add_natives(natives);
    g_native_runs = 0;
    CHECK_EQ(u.vu.run(0x40, 99), 100u);                          // what the function returned
    CHECK_EQ(u.vi(1), 0x7777);
    CHECK_EQ(u.vu.next(), 0x1230u);
    CHECK_EQ(g_native_runs, 1u);
    u.vu.run(0x40);
    CHECK_EQ(g_native_runs, 2u);
    // Another start of the same code, and a program with another hash, have none; a range outside the memory is not looked at
    u.vi(1) = 0;
    u.vu.run(0x48);
    CHECK_EQ(u.vi(1), 0);
    u.vu.run(0x80);
    CHECK_EQ(g_native_runs, 2u);
    // Other code at the same place: interpreted. The old code once more: translated
    Program other = add_to_vi1(5);
    u.load(other, 0x40);
    u.vi(1) = 0;
    u.vu.run(0x40);
    CHECK_EQ(u.vi(1), 5);
    CHECK_EQ(g_native_runs, 2u);
    u.load(p, 0x40);
    u.vu.run(0x40);
    CHECK_EQ(g_native_runs, 3u);
    // A program that has to stop at D or T is interpreted
    u.vu.stops = D_BIT;
    u.vi(1) = 0;
    u.vu.run(0x40);
    CHECK_EQ(u.vi(1), 3);
    CHECK_EQ(g_native_runs, 3u);
}

// `met` hears of each program once: of the bytes that it can reach, before it runs, and not of those that have a translation
TEST_CASE(programs_that_were_met) {
    struct Met { uint32_t start, begin; std::vector<uint8_t> code; };
    std::vector<Met> met;
    Unit u;
    Program first = add_to_vi1(1, 2), second = add_to_vi1(2, 4);
    u.load(first, 0);
    u.load(second, 0x100);
    u.vu.run(0);                                                 // nobody listens yet
    u.vu.met = [&](uint32_t start, uint32_t begin, std::span<const uint8_t> code) { met.push_back({start, begin, {code.begin(), code.end()}}); };
    for (int n = 0; n < 3; ++n) {
        u.vu.run(0);
        u.vu.run(0x100);
        u.vu.run(0x103);                                         // the same instruction
    }
    CHECK_EQ(met.size(), size_t(2));
    CHECK(met.at(0).start == 0 && met.at(0).begin == 0 && met.at(0).code.size() == first.bytes());
    CHECK(met.at(1).start == 0x100 && met.at(1).begin == 0x100 && met.at(1).code.size() == second.bytes());
    CHECK(std::memcmp(met.at(1).code.data(), second.words().data(), second.bytes()) == 0);
    // From the middle of a program, as MSCNT starts one: another start
    u.vu.run(0x108);
    CHECK_EQ(met.size(), size_t(3));
    CHECK(met.at(2).start == 0x108 && met.at(2).code.size() == second.bytes() - 8);
    // Games change their programs all the time, and bring the same ones back
    for (int n = 0; n < 3; ++n) {
        u.load(second, 0);
        u.vu.run(0);
        u.load(first, 0);
        u.vu.run(0);
    }
    CHECK_EQ(met.size(), size_t(4));
    // One that was translated is not told
    Program third = add_to_vi1(9);
    u.load(third, 0x200);
    const VectorUnit::Native natives[] = {native_for(u, 0x200, 0x200, third.bytes())};
    u.vu.add_natives(natives);
    u.vu.run(0x200);
    CHECK_EQ(met.size(), size_t(4));
}

TEST_CASE(code_that_changes) {
    Unit u;
    Program p;
    for (uint32_t n = 0; n < 8; ++n) p(IADDIU(1, 1, 1u << n));
    p.end();
    u.run(p);
    CHECK_EQ(u.vi(1), 0xFF);
    // One pair in the middle, told with the smallest range that has a byte of it
    const uint32_t word = IADDIU(1, 1, 0x1000).word;
    std::memcpy(u.code.data() + 3 * 8, &word, 4);
    u.vu.code_changed(3 * 8 + 3, 1);
    u.vi(1) = 0;
    u.vu.run(0);
    CHECK_EQ(u.vi(1), 0xFF - 8 + 0x1000);
    // Over the end of the memory, as the VIF writes
    Program q;
    q(IADDIU(2, 2, 1));
    q(IADDIU(2, 2, 2));
    q.end();
    for (int n = 0; n < 2; ++n) {
        const uint32_t size = uint32_t(u.code.size());
        const std::vector<uint32_t>& words = q.words();
        std::memcpy(u.code.data() + size - 8, words.data(), 8);
        std::memcpy(u.code.data(), words.data() + 2, 24);
        u.vu.code_changed(size - 8, 32);
        u.vi(2) = 0;
        u.vu.run(size - 8);
        CHECK_EQ(u.vi(2), 3);
        u.run(p);                                                // and other code there again
    }
}

// The registers between programs: those of the last one, with everything that was on its way
TEST_CASE(what_a_program_leaves) {
    Unit u;
    Program p;
    p(MULA(xyzw, 1, 1), DIV(0, lane_w, 1, lane_x));
    p(CLIP(1, 0), ESADD(1));
    p(NOP | E_BIT, RINIT(1, lane_y));
    p(ADD(y, 2, 1, 1));
    u.vf(1) = same(kTwo);
    CHECK_EQ(u.run(p), 12u);                                     // the elementary function: 1 + 11
    const VuRegisters& r = u.vu.registers;
    EXPECT_VECTOR(r.acc, same(kFour), "ACC");
    CHECK_EQ(r.q.u32, kHalf);
    CHECK_EQ(r.p.u32, 0x41400000u);
    CHECK_EQ(r.clip, 0x15u);
    CHECK_EQ(r.r, kOne);
    CHECK_EQ(r.mac, 0u);
    EXPECT_VECTOR(u.vf(2), bits(0, kFour, 0, 0), "vf2");
    // The next program sees all of it at once
    Program q;
    q(MULq(xyzw, 3, 1), MFP(xyzw, 4));
    q(FCGET(1));
    q.end();
    u.run(q);
    EXPECT_VECTOR(u.vf(3), same(kOne), "Q");
    EXPECT_VECTOR(u.vf(4), same(0x41400000), "P");
    CHECK_EQ(u.vi(1), 0x15);
}

// Unit 0 and coprocessor 2 have one set of registers: everything goes over, and everything comes back
TEST_CASE(registers_of_coprocessor_2) {
    Unit u(0);
    EeContext ctx;
    ctx.vf[0] = floats(0, 0, 0, 1);
    for (unsigned n = 1; n < 32; ++n) ctx.vf[n] = bits(n, 0x100 + n, 0x200 + n, 0x300 + n);
    for (unsigned n = 1; n < 16; ++n) ctx.vi[n] = uint16_t(0xF000 + n);
    ctx.vacc = bits(1, 2, 3, 4);
    ctx.vacc_over = 5;
    ctx.vu_status = 0xFC0;
    ctx.vu_mac = 0x4321;
    ctx.vu_clip = 0x654321;
    ctx.vu_r = 0x3F812345;
    ctx.vu_i.u32 = 11;
    ctx.vu_q.u32 = 12;
    ctx.vu_p.u32 = 13;
    u.vu.take(ctx);
    const VuRegisters& r = u.vu.registers;
    CHECK(std::memcmp(r.vf, ctx.vf, sizeof r.vf) == 0 && std::memcmp(r.vi, ctx.vi, sizeof r.vi) == 0 && equal(r.acc, ctx.vacc) && r.acc_over == 5);
    CHECK(r.status == 0xFC0 && r.mac == 0x4321 && r.clip == 0x654321 && r.r == 0x3F812345 && r.i.u32 == 11 && r.q.u32 == 12 && r.p.u32 == 13);
    Program p;
    for (uint32_t n = 1; n < 32; ++n) p(MR32(xyzw, n, n));
    for (uint32_t n = 1; n < 16; ++n) p(IADDIU(n, n, 0x100));
    p.end();
    u.run(p);
    EeContext after;
    u.vu.give(after);
    EXPECT_VECTOR(after.vf[0], floats(0, 0, 0, 1), "vf0");
    for (unsigned n = 1; n < 32; ++n) EXPECT_VECTOR(after.vf[n], bits(0x100 + n, 0x200 + n, 0x300 + n, n), "a register");
    for (unsigned n = 1; n < 16; ++n) CHECK_EQ(after.vi[n], 0xF100 + n);
    CHECK(equal(after.vacc, ctx.vacc) && after.vacc_over == 5 && after.vu_status == 0xFC0 && after.vu_mac == 0x4321 && after.vu_clip == 0x654321);
    CHECK(after.vu_r == 0x3F812345 && after.vu_i.u32 == 11 && after.vu_q.u32 == 12 && after.vu_p.u32 == 13);
    CHECK_EQ(after.vu_tpc, p.pairs());                           // in instructions: the one after the end
}

// From quadword 0x400 on unit 0 sees the registers of unit 1
TEST_CASE(the_window_on_unit_1) {
    Unit zero(0), one(1);
    zero.vu.unit1 = &one.vu;
    VuRegisters& r = one.vu.registers;
    for (uint32_t n = 1; n < 32; ++n) r.vf[n] = bits(4 * n, 4 * n + 1, 4 * n + 2, 4 * n + 3);
    for (uint32_t n = 1; n < 16; ++n) r.vi[n] = uint16_t(0xAB00 + n);
    r.status = 0xFFF;
    r.mac = 0x1111;
    r.clip = 0x222222;
    r.r = 0x3F833333;
    r.i.u32 = 0x44444444;
    r.q.u32 = 0x55555555;
    r.p.u32 = 0x66666666;
    Program p;
    p(LQ(xyzw, 1, 7, 1));                                        // vf7
    p(LQ(xyzw, 2, 0, 1));                                        // vf0
    p(ILW(z, 2, 31, 1));                                         // vf31z
    p(LQ(xyzw, 3, 0x25, 1));                                     // vi5
    for (int n = 0; n < 8; ++n) p(LQ(xyzw, 10 + uint32_t(n), 0x30 + n, 1));                                    // status ...
    p(SQ(yw, 4, 9, 1));
    p(SQ(xyzw, 4, 0, 1));                                        // vf0 stays
    p(SQ(xyzw, 4, 0x26, 1));                                     // vi6
    p(ISW(x, 5, 0x27, 1));                                       // vi7
    p(SQ(xyzw, 4, 0x20, 1));                                     // vi0 stays
    for (int n = 0; n < 8; ++n) p(SQ(xyzw, 6, 0x30 + n, 1));
    p.end();
    zero.vi(1) = 0x400;
    zero.vi(5) = 0x9999;
    zero.vf(4) = bits(0x10012345, 0x10023456, 0x10034567, 0x10045678);
    zero.vf(6) = same(0x01234567);
    zero.run(p);
    EXPECT_VECTOR(zero.vf(1), bits(28, 29, 30, 31), "vf7");
    EXPECT_VECTOR(zero.vf(2), bits(0, 0, 0, kOne), "vf0");
    CHECK_EQ(zero.vi(2), 31 * 4 + 2);
    EXPECT_VECTOR(zero.vf(3), bits(0xAB05, 0, 0, 0), "vi5");
    const uint32_t control[8] = {0xFFF, 0x1111, 0x222222, 0, 0x033333, 0x44444444, 0x55555555, 0x66666666};
    for (unsigned n = 0; n < 8; ++n) EXPECT_VECTOR(zero.vf(10 + n), bits(control[n], 0, 0, 0), "control register " + std::to_string(16 + n));
    EXPECT_VECTOR(r.vf[9], bits(36, 0x10023456, 38, 0x10045678), "vf9");
    EXPECT_VECTOR(r.vf[0], bits(0, 0, 0, kOne), "vf0 of unit 1");
    CHECK_EQ(r.vi[0], 0);
    CHECK_EQ(r.vi[6], 0x2345);
    CHECK_EQ(r.vi[7], 0x9999);
    CHECK(r.status == 0x57F && r.mac == 0x1111 && r.clip == 0x234567 && r.r == (0x234567 | kOne) && r.i.u32 == 0x01234567 && r.q.u32 == 0x01234567 && r.p.u32 == 0x01234567);
    // Its own memory is as it was, and without a unit 1 the window is there too
    for (const uint8_t byte : zero.data) if (byte) { CHECK(!"the window wrote into the memory"); break; }
    zero.vu.unit1 = nullptr;
    zero.run(p);
    EXPECT_VECTOR(zero.vf(1), same(0), "a register that nobody has");
    EXPECT_VECTOR(zero.vf(2), bits(0, 0, 0, kOne), "vf0 again");
}

// The D and T bits stop a program at once when they are asked to, and mean nothing otherwise. M never does
TEST_CASE(programs_that_are_stopped) {
    Unit u;
    Program p;
    p(NOP | M_BIT, IADDIU(1, 1, 1));
    p(NOP | T_BIT, IADDIU(1, 1, 2));
    p(NOP | D_BIT, IADDIU(1, 1, 4));
    p(NOP, IADDIU(1, 1, 8));
    p.end();
    const struct { uint32_t stops, stopped; int sum; uint32_t next; } cases[] = {{0, 0, 15, 6 * 8}, {T_BIT, T_BIT, 3, 2 * 8}, {D_BIT, D_BIT, 7, 3 * 8}, {D_BIT | T_BIT, T_BIT, 3, 2 * 8}};
    for (const auto& c : cases) {
        u.vi(1) = 0;
        u.vu.stops = c.stops;
        u.run(p);
        CHECK_EQ(u.vi(1), c.sum);
        CHECK_EQ(u.vu.stopped, c.stopped);
        CHECK_EQ(u.vu.next(), c.next);
    }
    // And from there on
    u.vu.stops = D_BIT;
    u.vi(1) = 0;
    u.vu.run(u.vu.next());
    CHECK_EQ(u.vi(1), 4);
    u.vu.run(u.vu.next());
    CHECK_EQ(u.vi(1), 12);
    CHECK_EQ(u.vu.stopped, 0u);
}

// A half that is no instruction, or that only unit 1 has, does nothing, and the other half does what it says
TEST_CASE(what_is_passed_over) {
    Unit u(0);
    Program p;
    p(UpperWord{0x30}, IADDIU(1, 0, 5));
    p(ADDi(x, 1, 1), LowerWord{0x06000000});
    p(ADDi(y, 1, 1), XGKICK(1));
    p(ADDi(z, 1, 1), ESADD(1));
    p(ADDi(w, 1, 1), MFP(xyzw, 2));
    p(XTOP(1));
    p(WAITP);
    p.end();
    u.vu.registers.i.u32 = kOne;
    u.vf(2) = same(7);
    u.vu.top = 99;
    unsigned kicks = 0;
    u.vu.kick = [&](uint32_t) { ++kicks; };
    u.run(p);
    CHECK_EQ(u.vi(1), 5);
    EXPECT_VECTOR(u.vf(1), same(kOne), "the upper halves");
    EXPECT_VECTOR(u.vf(2), same(7), "MFP");
    CHECK_EQ(kicks, 0u);
    // XGKICK without anybody who takes packets goes on
    Unit one;
    Program q;
    q(XGKICK(0));
    q(IADDIU(1, 0, 6));
    q.end();
    one.run(q);
    CHECK_EQ(one.vi(1), 6);
}

// The limit is the program's length, and it ends
TEST_CASE(a_program_as_long_as_its_limit) {
    Unit u;
    Program p;
    p.nops(998);
    p.end();
    u.load(p);
    CHECK_EQ(u.vu.run(0, 1000), 1000u);
}

namespace {
Unit* g_endless = nullptr;
// Where a program that does not end arrives. Nothing comes back from here, so this is the end of the test as well.
void stopped(const char* text) {
    std::printf("  %s\n", text);
    CHECK(std::strstr(text, "unit 1") && std::strstr(text, "at 0200") && std::strstr(text, "1000 cycles"));
    // Pairs 0 and 1, then three in a circle: the 1001st to begin is pair 2 + (1000 - 2) % 3
    CHECK(std::strstr(text, "at 0220") && std::strstr(text, "iaddiu vi1, vi1, 1"));
    CHECK_EQ(g_endless->vi(1), 332);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    std::_Exit(nue_test::failures() ? 1 : 0);
}
}  // namespace

TEST_CASE(a_program_that_never_ends) {
    Unit u;
    Program p;
    p.nops(2);
    const int again = p.here();
    p(NOP);
    p(B(again));
    p(IADDIU(1, 1, 1));
    u.load(p, 0x200);
    g_endless = &u;
    mips::set_fatal_handler(stopped);
    u.vu.run(0x200, 1000);
    CHECK(!"the program was stopped");
}

TEST_MAIN_BEGIN
RUN(translations_stand_for_their_programs);
RUN(programs_that_were_met);
RUN(code_that_changes);
RUN(what_a_program_leaves);
RUN(registers_of_coprocessor_2);
RUN(the_window_on_unit_1);
RUN(programs_that_are_stopped);
RUN(what_is_passed_over);
RUN(a_program_as_long_as_its_limit);
RUN(a_program_that_never_ends);                                  // the last one: it does not come back
TEST_MAIN_END
