// What each instruction does to the registers, the flags and the memory, through whole programs.
//
// Sums, products, maxima, conversions, the divider and their flags: compared with tests/legacy/mips/ee_float_reference.hpp, the same rules of the numbers written another way, which itself was asked for 901 answers of a
// console (test_ee_float_ops). Everything else: the definition of the instruction, written out here.
#include "unit_support.hpp"

#include "mips/ee_float_reference.hpp"

#include <functional>

using namespace vu_test;
namespace reference = ee_float_reference;

namespace {

// One operation of the upper half with operands made at random: a program that runs it, reads MAC, status and the clip flags four pairs later, and repeats it with other registers. The accumulator is made first, by a sum
// that may go over the largest number.
struct Form {
    const char* name;
    char symbol;                                                 // + - * a (acc + product) s (acc - product) < > x (opmula) X (opmsub)
    char operand;                                                // v, x y z w, q, i
    bool to_acc;
    std::function<UpperWord(Dest dest, uint32_t fd, uint32_t fs, uint32_t ft)> word;
};

#define FORM_THREE(name, symbol) \
    {#name, symbol, 'v', false, name}, \
    {#name "x", symbol, 'x', false, [](Dest d, uint32_t fd, uint32_t fs, uint32_t ft) { return name##bc(d, fd, fs, ft, lane_x); }}, \
    {#name "y", symbol, 'y', false, [](Dest d, uint32_t fd, uint32_t fs, uint32_t ft) { return name##bc(d, fd, fs, ft, lane_y); }}, \
    {#name "z", symbol, 'z', false, [](Dest d, uint32_t fd, uint32_t fs, uint32_t ft) { return name##bc(d, fd, fs, ft, lane_z); }}, \
    {#name "w", symbol, 'w', false, [](Dest d, uint32_t fd, uint32_t fs, uint32_t ft) { return name##bc(d, fd, fs, ft, lane_w); }}, \
    {#name "i", symbol, 'i', false, [](Dest d, uint32_t fd, uint32_t fs, uint32_t) { return name##i(d, fd, fs); }}
#define FORM_Q(name, symbol) {#name "q", symbol, 'q', false, [](Dest d, uint32_t fd, uint32_t fs, uint32_t) { return name##q(d, fd, fs); }}
#define FORM_ACC(name, symbol) \
    {#name, symbol, 'v', true, [](Dest d, uint32_t, uint32_t fs, uint32_t ft) { return name(d, fs, ft); }}, \
    {#name "x", symbol, 'x', true, [](Dest d, uint32_t, uint32_t fs, uint32_t ft) { return name##bc(d, fs, ft, lane_x); }}, \
    {#name "y", symbol, 'y', true, [](Dest d, uint32_t, uint32_t fs, uint32_t ft) { return name##bc(d, fs, ft, lane_y); }}, \
    {#name "z", symbol, 'z', true, [](Dest d, uint32_t, uint32_t fs, uint32_t ft) { return name##bc(d, fs, ft, lane_z); }}, \
    {#name "w", symbol, 'w', true, [](Dest d, uint32_t, uint32_t fs, uint32_t ft) { return name##bc(d, fs, ft, lane_w); }}, \
    {#name "i", symbol, 'i', true, [](Dest d, uint32_t, uint32_t fs, uint32_t) { return name##i(d, fs); }}, \
    {#name "q", symbol, 'q', true, [](Dest d, uint32_t, uint32_t fs, uint32_t) { return name##q(d, fs); }}

const std::vector<Form>& forms() {
    static const std::vector<Form> list = {
        FORM_THREE(ADD, '+'), FORM_THREE(SUB, '-'), FORM_THREE(MUL, '*'), FORM_THREE(MADD, 'a'), FORM_THREE(MSUB, 's'), FORM_THREE(MAX, '>'), FORM_THREE(MINI, '<'),
        FORM_Q(ADD, '+'), FORM_Q(SUB, '-'), FORM_Q(MUL, '*'), FORM_Q(MADD, 'a'), FORM_Q(MSUB, 's'),
        FORM_ACC(ADDA, '+'), FORM_ACC(SUBA, '-'), FORM_ACC(MULA, '*'), FORM_ACC(MADDA, 'a'), FORM_ACC(MSUBA, 's'),
        {"OPMULA", 'x', 'v', true, [](Dest, uint32_t, uint32_t fs, uint32_t ft) { return OPMULA(fs, ft); }},
        {"OPMSUB", 'X', 'v', false, [](Dest, uint32_t fd, uint32_t fs, uint32_t ft) { return OPMSUB(fd, fs, ft); }},
    };
    return list;
}
#undef FORM_THREE
#undef FORM_Q
#undef FORM_ACC

reference::Outcome one_lane(char symbol, uint32_t acc, bool over, uint32_t a, uint32_t b) {
    switch (symbol) {
    case '+': return reference::add(a, b);
    case '-': return reference::sub(a, b);
    case '*': case 'x': return reference::mul(a, b);
    case 'a': return reference::madd(acc, over, a, b, false);
    case 's': case 'X': return reference::madd(acc, over, a, b, true);
    case '>': return {reference::maximum(a, b)};
    default: return {reference::minimum(a, b)};
    }
}

Vec4 merged(const Vec4& before, const Vec4& v, uint32_t dest) {
    Vec4 r = before;
    for (unsigned n = 0; n < 4; ++n) if (dest >> (3 - n) & 1) r.u32[n] = v.u32[n];
    return r;
}

}  // namespace

TEST_CASE(sums_products_and_their_flags) {
    CHECK_EQ(forms().size(), size_t(7 * 6 + 5 + 5 * 7 + 2));
    reference::Random random;
    Unit u;
    const Dest dests[] = {xyzw, xyz, x, w, yz, xw, none};
    unsigned overflows = 0, accumulators_over = 0, underflows = 0;
    for (const Form& f : forms()) {
        // fd apart from the operands; over the first one; over the second one; vf0
        for (const uint32_t fd : {3u, 1u, 2u, 0u}) {
            if (f.to_acc && fd != 3) continue;
            for (const Dest dest : dests) {
                Program p;
                p(ADDA(xyzw, 4, 5));                             // the accumulator, and what it remembers
                p.nops(4);
                p(FSSET(0));
                p.nops(4);
                p(f.word(dest, fd, 1, 2));
                p.nops(3);
                p(FMOR(1, 0));
                p(FSOR(2, 0));
                p.end();
                u.load(p);
                const uint32_t lanes = f.symbol == 'x' || f.symbol == 'X' ? uint32_t(xyz) : uint32_t(dest);
                for (int n = 0; n < 24; ++n) {
                    Vec4 a, b, first, second, old;
                    for (unsigned i = 0; i < 4; ++i) {
                        a.u32[i] = random.operand();
                        b.u32[i] = random.beside(a.u32[i]);
                        first.u32[i] = random.operand();
                        second.u32[i] = random.beside(first.u32[i]);
                        old.u32[i] = random.next();
                    }
                    if (n % 6 == 0) first.u32[n / 6] = second.u32[n / 6] = 0x7F800000;                      // together over the largest number
                    VuRegisters& r = u.vu.registers;
                    r.vf[1] = a;
                    r.vf[2] = b;
                    if (fd == 3) r.vf[3] = old;
                    r.vf[4] = first;
                    r.vf[5] = second;
                    r.q.u32 = random.operand();
                    r.i.u32 = random.operand();
                    reference::Outcome acc[4], out[4];
                    for (unsigned i = 0; i < 4; ++i) {
                        acc[i] = reference::add(first.u32[i], second.u32[i]);
                        uint32_t left = a.u32[i], right = b.u32[i];
                        if (f.symbol == 'x' || f.symbol == 'X') {
                            left = i < 3 ? a.u32[(i + 1) % 3] : 0;
                            right = i < 3 ? b.u32[(i + 2) % 3] : 0;
                        } else if (f.operand == 'q') {
                            right = r.q.u32;
                        } else if (f.operand == 'i') {
                            right = r.i.u32;
                        } else if (f.operand != 'v') {
                            right = b.u32[f.operand == 'w' ? 3 : f.operand - 'x'];
                        }
                        out[i] = one_lane(f.symbol, acc[i].bits, acc[i].over, left, right);
                        if (lanes >> (3 - i) & 1) { overflows += out[i].over; underflows += out[i].under; }
                        accumulators_over += acc[i].over;
                    }
                    const Vec4 before_acc = bits(acc[0].bits, acc[1].bits, acc[2].bits, acc[3].bits), result = bits(out[0].bits, out[1].bits, out[2].bits, out[3].bits);
                    const Vec4 before = r.vf[fd];
                    u.vu.run(0, 100);
                    const std::string what = std::string(f.name) + ", lanes " + std::to_string(lanes) + ", to vf" + std::to_string(fd);
                    if (f.to_acc) {
                        EXPECT_VECTOR(r.acc, merged(before_acc, result, lanes), what);
                    } else {
                        EXPECT_VECTOR(r.acc, before_acc, what + ": the accumulator");
                        EXPECT_VECTOR(r.vf[fd], fd ? merged(before, result, lanes) : bits(0, 0, 0, kOne), what);
                    }
                    if (f.symbol == '>' || f.symbol == '<') {
                        EXPECT(r.vi[1], reference::mac(acc, 15), what + ": MAC is the sum's before it");
                    } else {
                        const uint32_t mac = reference::mac(out, lanes);
                        EXPECT(r.vi[1], mac, what + ": MAC");
                        EXPECT(r.vi[2] & 0x3CF, reference::status(0, mac, out, lanes) & 0x3CF, what + ": status");
                    }
                    if (nue_test::failures() > 20) return;
                }
            }
        }
    }
    CHECK(overflows > 100 && underflows > 100 && accumulators_over > 100);
}

// What went over the largest number is remembered for each lane of the accumulator, by the last instruction that wrote it
TEST_CASE(the_accumulator_remembers) {
    Unit u;
    Program p;
    p(ADDA(xyzw, 1, 1));                                         // over in all lanes
    p(MULA(xz, 2, 2));                                           // 1 in x and z
    p(MADDA(xy, 2, 2));                                          // x: 2; y stays over, whatever is added
    p(MADD(xyzw, 3, 2, 2));
    p.end();
    u.vf(1) = same(0x7F800000);
    u.vf(2) = same(kOne);
    u.run(p);
    EXPECT_VECTOR(u.vf(3), bits(0x40400000, kLargest, kTwo, kLargest), "vf3");
    CHECK_EQ(u.vu.registers.acc_over, 0b0101);
    // And so it is for the next program
    Program q;
    q(MSUB(xyzw, 4, 2, 2));
    q.end();
    u.run(q);
    EXPECT_VECTOR(u.vf(4), bits(kOne, kLargest, 0, kLargest), "vf4");
}

TEST_CASE(conversions_and_absolute_values) {
    reference::Random random;
    Unit u;
    Program p;
    p(ITOF0(xyzw, 2, 1));
    p(ITOF4(xyzw, 3, 1));
    p(ITOF12(xyzw, 4, 1));
    p(ITOF15(xyzw, 5, 1));
    p(FTOI0(xyzw, 6, 1));
    p(FTOI4(xyzw, 7, 1));
    p(FTOI12(xyzw, 8, 1));
    p(FTOI15(xyzw, 9, 1));
    p(ABS(xyzw, 10, 1));
    p(ABS(yw, 11, 1));
    p(ITOF0(xyzw, 0, 1));
    p.end();
    u.load(p);
    const int places[4] = {0, 4, 12, 15};
    for (int n = 0; n < 500; ++n) {
        Vec4 v;
        for (uint32_t& lane : v.u32) lane = random.operand();
        u.vf(1) = v;
        u.vf(11) = same(7);
        u.vu.run(0, 100);
        for (unsigned k = 0; k < 4; ++k) {
            Vec4 from, to;
            for (unsigned i = 0; i < 4; ++i) {
                from.u32[i] = reference::from_int(v.u32[i], places[k]);
                to.u32[i] = reference::to_int(v.u32[i], places[k]);
            }
            EXPECT_VECTOR(u.vf(2 + k), from, "ITOF" + std::to_string(places[k]));
            EXPECT_VECTOR(u.vf(6 + k), to, "FTOI" + std::to_string(places[k]));
        }
        const Vec4 absolute = bits(v.u32[0] & kLargest, v.u32[1] & kLargest, v.u32[2] & kLargest, v.u32[3] & kLargest);
        EXPECT_VECTOR(u.vf(10), absolute, "ABS");
        EXPECT_VECTOR(u.vf(11), merged(same(7), absolute, yw), "ABS.yw");
        EXPECT_VECTOR(u.vf(0), bits(0, 0, 0, kOne), "vf0");
        CHECK_EQ(u.vu.registers.mac, 0u);
    }
}

TEST_CASE(quotients_and_roots) {
    reference::Random random;
    Unit u;
    Program p;
    p(DIV(1, lane_y, 2, lane_z));
    p(WAITQ);
    p(MULq(w, 3, 0));
    p(FSAND(1, 0xC30));
    p(FSSET(0));
    p.nops(4);
    p(SQRT(2, lane_z));
    p(WAITQ);
    p(MULq(w, 4, 0));
    p(FSAND(2, 0xC30));
    p(FSSET(0));
    p.nops(4);
    p(RSQRT(1, lane_y, 2, lane_z));
    p(WAITQ);
    p(MULq(w, 5, 0));
    p(FSAND(3, 0xC30));
    p.end();
    u.load(p);
    const auto status = [](const reference::Outcome& r) { return (r.invalid ? 0x410u : 0u) | (r.by_zero ? 0x820u : 0u); };
    const auto times_one = [](uint32_t v) { return reference::mul(kOne, v).bits; };                                     // the program looks at Q with a product
    for (int n = 0; n < 3000; ++n) {
        const uint32_t a = random.operand(), b = random.beside(a);
        u.vf(1) = bits(1, a, 2, 3);
        u.vf(2) = bits(4, 5, b, 6);
        u.vu.registers.status = 0;
        u.vu.run(0, 200);
        const reference::Outcome wanted[3] = {reference::div(a, b), reference::root(b), reference::rsqrt(a, b)};
        for (unsigned k = 0; k < 3; ++k) {
            EXPECT(u.vf(3 + k).u32[3], times_one(wanted[k].bits), "Q " + std::to_string(k));
            EXPECT(u.vi(1 + k), status(wanted[k]), "status " + std::to_string(k));
        }
        EXPECT(u.vu.registers.q.u32, wanted[2].bits, "Q at the end");
        if (nue_test::failures() > 20) return;
    }
}

TEST_CASE(loads_and_stores) {
    for (const unsigned number : {0u, 1u}) {
        Unit u(number);
        const uint32_t quadwords = uint32_t(u.data.size() / 16);
        const auto fill = [&] { for (uint32_t q = 0; q < quadwords; ++q) u.set_quad(q, bits(4 * q, 4 * q + 1, 4 * q + 2, 0xABCD0000 + 4 * q + 3)); };
        const Vec4 old = bits(0xAAAAAAAA, 0xBBBBBBBB, 0xCCCCCCCC, 0xDDDDDDDD);
        // Addresses are quadwords, 16 bits wide with the offset, and begin again after the end of the memory. Unit 0 has something else from 0x400 on: test_unit.cpp
        const struct { uint32_t base; int offset; } places[] = {{0, 0}, {5, 7}, {5, -5}, {quadwords - 1, 1}, {0, -1}, {quadwords + 3, 0}, {0xFFFF, 2}, {0x800, 0xFF}, {3, 0x3F}};
        for (const auto& place : places) {
            const uint32_t at = (place.base + uint32_t(place.offset)) & 0xFFFF;
            if (number == 0 && (at & 0x400)) continue;
            const uint32_t q = at % quadwords;
            for (const Dest dest : {xyzw, x, y, z, w, xz, yzw}) {
                fill();
                const Vec4 there = u.quad(q);
                Program p;
                p(LQ(dest, 1, place.offset, 5));
                p(SQ(dest, 2, place.offset, 5));
                p(LQ(dest, 0, place.offset, 5));
                p.end();
                u.vf(1) = u.vf(2) = old;
                u.vi(5) = uint16_t(place.base);
                u.run(p);
                EXPECT_VECTOR(u.vf(1), merged(old, there, dest), "LQ");
                EXPECT_VECTOR(u.quad(q), merged(there, old, dest), "SQ");
                EXPECT_VECTOR(u.vf(0), bits(0, 0, 0, kOne), "LQ to vf0");
                CHECK_EQ(u.vi(5), uint16_t(place.base));
            }
        }
        // Counting: up after the access, down before it. vi0 does not count, and vf0 is stored as it is
        fill();
        Program p;
        p(LQI(xyzw, 1, 5));                                      // 20, then 21
        p(LQI(yz, 0, 5));                                        // 22
        p(LQD(xyzw, 2, 5));                                      // 21
        p(SQI(xyzw, 0, 5));                                      // at 21, then 22
        p(SQD(xw, 4, 5));                                        // at 21
        p(SQD(x, 4, 5));                                         // at 20
        p(LQI(xyzw, 6, 0));
        p(LQD(xyzw, 7, 0));
        p(SQI(w, 4, 0));
        p.end();
        u.vi(5) = 20;
        u.vf(4) = old;
        u.run(p);
        CHECK_EQ(u.vi(5), 20);
        CHECK_EQ(u.vi(0), 0);
        EXPECT_VECTOR(u.vf(1), bits(80, 81, 82, 0xABCD0053), "LQI");
        EXPECT_VECTOR(u.vf(2), bits(84, 85, 86, 0xABCD0057), "LQD");
        EXPECT_VECTOR(u.quad(21), bits(0xAAAAAAAA, 0, 0, 0xDDDDDDDD), "SQI of vf0, SQD.xw");
        EXPECT_VECTOR(u.quad(20), bits(0xAAAAAAAA, 81, 82, 0xABCD0053), "SQD.x");
        EXPECT_VECTOR(u.vf(6), bits(0, 1, 2, 0xABCD0003), "LQI of vi0");
        EXPECT_VECTOR(u.vf(7), bits(0, 1, 2, 0xABCD0003), "LQD of vi0");
        EXPECT_VECTOR(u.quad(0), bits(0, 1, 2, 0xDDDDDDDD), "SQI to vi0");
        // Integer registers: the lower half of a lane; stored, 32 bits
        fill();
        Program i;
        i(ILW(x, 1, 3, 5));
        i(ILW(w, 2, -1, 5));
        i(ILWR(z, 3, 5));
        i(ISW(yw, 6, 1, 5));
        i(ISWR(x, 6, 5));
        i(ILW(x, 0, 3, 5));
        i.end();
        u.vi(5) = 30;
        u.vi(6) = 0xFEDC;
        u.run(i);
        CHECK_EQ(u.vi(1), 33 * 4);
        CHECK_EQ(u.vi(2), 29 * 4 + 3);
        CHECK_EQ(u.vi(3), 30 * 4 + 2);
        CHECK_EQ(u.vi(0), 0);
        EXPECT_VECTOR(u.quad(31), bits(124, 0xFEDC, 126, 0xFEDC), "ISW");
        EXPECT_VECTOR(u.quad(30), bits(0xFEDC, 121, 122, 0xABCD007B), "ISWR");
    }
}

TEST_CASE(moves) {
    Unit u;
    Program p;
    p(MOVE(xz, 2, 1));
    p(MR32(xyzw, 3, 1));
    p(MR32(yw, 4, 1));
    p(MR32(xyzw, 5, 5));                                         // over itself
    p(MOVE(xyzw, 0, 1));
    p(MR32(xyzw, 0, 1));
    p(MTIR(1, 1, lane_x));
    p(MTIR(2, 1, lane_w));
    p(MTIR(0, 1, lane_x));
    p(MFIR(xyz, 6, 2));
    p(MFIR(w, 6, 0));
    p.end();
    const Vec4 v = bits(0x11112222, 0x33334444, 0x55556666, 0x7777F888), old = same(0xEEEEEEEE);
    u.vf(1) = v;
    u.vf(5) = v;
    u.vf(2) = u.vf(4) = u.vf(6) = old;
    u.run(p);
    EXPECT_VECTOR(u.vf(2), bits(0x11112222, 0xEEEEEEEE, 0x55556666, 0xEEEEEEEE), "MOVE");
    EXPECT_VECTOR(u.vf(3), bits(0x33334444, 0x55556666, 0x7777F888, 0x11112222), "MR32");
    EXPECT_VECTOR(u.vf(4), bits(0xEEEEEEEE, 0x55556666, 0xEEEEEEEE, 0x11112222), "MR32.yw");
    EXPECT_VECTOR(u.vf(5), bits(0x33334444, 0x55556666, 0x7777F888, 0x11112222), "MR32 over itself");
    EXPECT_VECTOR(u.vf(6), bits(0xFFFFF888, 0xFFFFF888, 0xFFFFF888, 0), "MFIR: a whole number with its sign");
    EXPECT_VECTOR(u.vf(0), bits(0, 0, 0, kOne), "vf0");
    CHECK_EQ(u.vi(0), 0);
    CHECK_EQ(u.vi(1), 0x2222);
    CHECK_EQ(u.vi(2), 0xF888);
}

TEST_CASE(what_the_flag_instructions_answer) {
    Unit u;
    VuRegisters& r = u.vu.registers;
    r.status = 0xA5C;
    r.mac = 0x8421;
    r.clip = 0x123456;
    Program p;
    p(FSAND(2, 0xF0F));
    p(FSOR(3, 0x003));
    p(FSEQ(4, 0xA5C));
    p(FSEQ(5, 0xA5D));
    p(FMAND(6, 10));
    p(FMOR(7, 11));
    p(FMEQ(8, 12));
    p(FMEQ(9, 10));
    p(FCGET(13));
    p(FCAND(0x000009));                                          // no bit in common
    p(IADD(14, 1, 0));
    p(FCAND(0x100000));
    p(IADD(15, 1, 0));
    p(FSAND(0, 0xFFF));
    p(FMOR(0, 11));
    p(FCGET(0));
    p.end();
    u.vi(1) = 7;
    u.vi(10) = 0x0FF0;
    u.vi(11) = 0x7000;
    u.vi(12) = 0x8421;
    u.run(p);
    CHECK_EQ(u.vi(2), 0xA0C);
    CHECK_EQ(u.vi(3), 0xA5F);
    CHECK_EQ(u.vi(4), 1);
    CHECK_EQ(u.vi(5), 0);
    CHECK_EQ(u.vi(6), 0x0420);
    CHECK_EQ(u.vi(7), 0xF421);
    CHECK_EQ(u.vi(8), 1);
    CHECK_EQ(u.vi(9), 0);
    CHECK_EQ(u.vi(13), 0x456);
    CHECK_EQ(u.vi(14), 0);
    CHECK_EQ(u.vi(15), 1);
    CHECK_EQ(u.vi(0), 0);
    const struct { LowerWord word; int wanted; } clip[] = {{FCEQ(0x123456), 1}, {FCEQ(0x123457), 0}, {FCOR(0xEDCBA9), 1}, {FCOR(0xEDCBA8), 0}, {FCOR(0xFFFFFF), 1}, {FCAND(0xFFFFFF), 1}, {FCAND(0), 0}};
    for (const auto& c : clip) {
        Program q;
        q(c.word);
        q.end();
        u.vi(1) = 9;
        u.run(q);
        CHECK_EQ(u.vi(1), c.wanted);
    }
    Program s;                                                   // the programs above changed no flag
    s.end();
    u.run(s);
    CHECK_EQ(r.status, 0xA5Cu);
    CHECK_EQ(r.mac, 0x8421u);
    CHECK_EQ(r.clip, 0x123456u);
    Program t;
    t(FCSET(0xABCDEF));
    t(FSSET(0x5FF));
    t.end();
    u.run(t);
    CHECK_EQ(r.clip, 0xABCDEFu);
    CHECK_EQ(r.status, 0x5C0u | 0x1C);                           // only the bits that stay
}

TEST_CASE(every_branch_with_every_sign) {
    Unit u;
    const uint16_t values[] = {0, 1, 0x7FFF, 0x8000, 0xFFFF};
    for (const uint16_t s : values) {
        for (const uint16_t t : values) {
            const int32_t n = int16_t(s);
            const struct { LowerWord (*word)(int label); bool wanted; } branches[] = {
                {[](int l) { return IBEQ(3, 2, l); }, s == t}, {[](int l) { return IBNE(3, 2, l); }, s != t}, {[](int l) { return IBLTZ(2, l); }, n < 0}, {[](int l) { return IBGTZ(2, l); }, n > 0},
                {[](int l) { return IBLEZ(2, l); }, n <= 0}, {[](int l) { return IBGEZ(2, l); }, n >= 0}, {[](int l) { return B(l); }, true}, {[](int l) { return BAL(5, l); }, true},
            };
            for (const auto& b : branches) {
                Program p;
                const int beyond = p.label();
                p(b.word(beyond));
                p(IADDIU(4, 4, 1));                              // the slot is executed either way
                p.end();
                p(IADDIU(4, 4, 0x100));
                p.mark(beyond);
                p(IADDIU(4, 4, 0x10));
                p.end();
                u.vi(2) = s;
                u.vi(3) = t;
                u.vi(4) = u.vi(5) = 0;
                u.run(p);
                CHECK_EQ(u.vi(4), b.wanted ? 0x11 : 0x01);
                CHECK_EQ(u.cycles, 5u - (b.wanted ? 0u : 1u));
            }
        }
    }
    // Links: BAL and JALR say where the pair after the slot is, JR goes back there. At an address of its own
    Program p;
    const int subroutine = p.label();
    p(IADDIU(6, 0, (0x300 >> 3) + 9));
    p(BAL(15, subroutine));
    p(NOP);
    p(JALR(14, 6));
    p(NOP);
    p(IADDIU(4, 4, 0x100));
    p.end();
    p.nops(1);
    p.mark(subroutine);                                          // pair 9
    p(IADDIU(4, 4, 1));
    p(IBNE(14, 0, subroutine));                                  // the second call has a link in vi14: once more, with it 0
    p(IADD(14, 0, 0));
    p(JR(15));
    p(IADDIU(15, 0, (0x300 >> 3) + 5));                          // JR has read vi15 already
    u.vi(4) = u.vi(14) = 0;
    u.run(p, 0x300);
    CHECK_EQ(u.vi(4), 0x103);
}

TEST_CASE(what_the_vif_and_the_receiver_of_packets_see) {
    for (const unsigned number : {0u, 1u}) {
        Unit u(number);
        std::vector<uint32_t> kicked;
        u.vu.kick = [&](uint32_t quadword) { kicked.push_back(quadword); };
        u.vu.top = 0x5A5;
        u.vu.itop = 0x7C3;
        Program p;
        p(XITOP(1));
        if (number) {
            p(XTOP(2));
            p(XTOP(0));
            p(XGKICK(3));
        }
        p.end();
        u.vi(3) = 0xFC12;                                        // ten bits count
        u.set_quad(0x12, bits(0x8000, 0, 0, 0));
        u.run(p);
        CHECK_EQ(u.vi(0), 0);
        CHECK_EQ(u.vi(1), number ? 0x3C3 : 0xC3);
        CHECK_EQ(u.vi(2), number ? 0x1A5 : 0);
        CHECK_EQ(kicked.size(), size_t(number));
        if (number) CHECK_EQ(kicked.at(0), 0x12u);
    }
}

TEST_MAIN_BEGIN
RUN(sums_products_and_their_flags);
RUN(the_accumulator_remembers);
RUN(conversions_and_absolute_values);
RUN(quotients_and_roots);
RUN(loads_and_stores);
RUN(moves);
RUN(what_the_flag_instructions_answer);
RUN(every_branch_with_every_sign);
RUN(what_the_vif_and_the_receiver_of_packets_see);
TEST_MAIN_END
