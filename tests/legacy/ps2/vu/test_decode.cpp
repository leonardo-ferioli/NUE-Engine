// The decoder: every instruction of both halves by its word, as the assembler of the tests writes it (its numbers are those of Play! and ps2autotests), its fields and its text; what is no instruction; and what each
// instruction asks of the pipelines, by the table of ps2tek ("VU Pipelining") and by the operands that its text names.
#include "unit_support.hpp"

#include "nue_legacy/ps2/vu/reach.hpp"
#include "nue_legacy/ps2/vu/timing.hpp"

#include <set>

using namespace vu_test;
namespace vu = nue::legacy::ps2::vu;

namespace {

struct UpperCase { UpperWord word; const char* text; };
struct LowerCase { LowerWord word; const char* text; };

// Two registers for each field, so that no two fields can be taken for one another
const std::vector<UpperCase>& upper_cases() {
    static const std::vector<UpperCase> cases = {
        {NOP, "nop"},
        {ADDbc(xyzw, 3, 14, 25, lane_x), "addx.xyzw vf3, vf14, vf25x"}, {ADDbc(x, 3, 14, 25, lane_y), "addy.x vf3, vf14, vf25y"}, {ADDbc(y, 3, 14, 25, lane_z), "addz.y vf3, vf14, vf25z"}, {ADDbc(z, 3, 14, 25, lane_w), "addw.z vf3, vf14, vf25w"},
        {SUBbc(w, 3, 14, 25, lane_x), "subx.w vf3, vf14, vf25x"}, {SUBbc(xy, 3, 14, 25, lane_y), "suby.xy vf3, vf14, vf25y"}, {SUBbc(xz, 3, 14, 25, lane_z), "subz.xz vf3, vf14, vf25z"}, {SUBbc(xw, 3, 14, 25, lane_w), "subw.xw vf3, vf14, vf25w"},
        {MADDbc(yz, 3, 14, 25, lane_x), "maddx.yz vf3, vf14, vf25x"}, {MADDbc(yw, 3, 14, 25, lane_y), "maddy.yw vf3, vf14, vf25y"}, {MADDbc(zw, 3, 14, 25, lane_z), "maddz.zw vf3, vf14, vf25z"}, {MADDbc(xyz, 3, 14, 25, lane_w), "maddw.xyz vf3, vf14, vf25w"},
        {MSUBbc(xyw, 3, 14, 25, lane_x), "msubx.xyw vf3, vf14, vf25x"}, {MSUBbc(xzw, 3, 14, 25, lane_y), "msuby.xzw vf3, vf14, vf25y"}, {MSUBbc(yzw, 3, 14, 25, lane_z), "msubz.yzw vf3, vf14, vf25z"}, {MSUBbc(xyzw, 3, 14, 25, lane_w), "msubw.xyzw vf3, vf14, vf25w"},
        {MAXbc(xyzw, 31, 0, 16, lane_x), "maxx.xyzw vf31, vf0, vf16x"}, {MAXbc(xyzw, 31, 0, 16, lane_y), "maxy.xyzw vf31, vf0, vf16y"}, {MAXbc(xyzw, 31, 0, 16, lane_z), "maxz.xyzw vf31, vf0, vf16z"}, {MAXbc(xyzw, 31, 0, 16, lane_w), "maxw.xyzw vf31, vf0, vf16w"},
        {MINIbc(xyzw, 31, 0, 16, lane_x), "minix.xyzw vf31, vf0, vf16x"}, {MINIbc(xyzw, 31, 0, 16, lane_y), "miniy.xyzw vf31, vf0, vf16y"}, {MINIbc(xyzw, 31, 0, 16, lane_z), "miniz.xyzw vf31, vf0, vf16z"}, {MINIbc(xyzw, 31, 0, 16, lane_w), "miniw.xyzw vf31, vf0, vf16w"},
        {MULbc(xyzw, 1, 2, 4, lane_x), "mulx.xyzw vf1, vf2, vf4x"}, {MULbc(xyzw, 1, 2, 4, lane_y), "muly.xyzw vf1, vf2, vf4y"}, {MULbc(xyzw, 1, 2, 4, lane_z), "mulz.xyzw vf1, vf2, vf4z"}, {MULbc(xyzw, 1, 2, 4, lane_w), "mulw.xyzw vf1, vf2, vf4w"},
        {MULq(xyz, 8, 16), "mulq.xyz vf8, vf16, Q"}, {MAXi(xyz, 8, 16), "maxi.xyz vf8, vf16, I"}, {MULi(xyz, 8, 16), "muli.xyz vf8, vf16, I"}, {MINIi(xyz, 8, 16), "minii.xyz vf8, vf16, I"},
        {ADDq(xyz, 8, 16), "addq.xyz vf8, vf16, Q"}, {MADDq(xyz, 8, 16), "maddq.xyz vf8, vf16, Q"}, {ADDi(xyz, 8, 16), "addi.xyz vf8, vf16, I"}, {MADDi(xyz, 8, 16), "maddi.xyz vf8, vf16, I"},
        {SUBq(xyz, 8, 16), "subq.xyz vf8, vf16, Q"}, {MSUBq(xyz, 8, 16), "msubq.xyz vf8, vf16, Q"}, {SUBi(xyz, 8, 16), "subi.xyz vf8, vf16, I"}, {MSUBi(xyz, 8, 16), "msubi.xyz vf8, vf16, I"},
        {ADD(xw, 5, 10, 20), "add.xw vf5, vf10, vf20"}, {MADD(xw, 5, 10, 20), "madd.xw vf5, vf10, vf20"}, {MUL(xw, 5, 10, 20), "mul.xw vf5, vf10, vf20"}, {MAX(xw, 5, 10, 20), "max.xw vf5, vf10, vf20"},
        {SUB(xw, 5, 10, 20), "sub.xw vf5, vf10, vf20"}, {MSUB(xw, 5, 10, 20), "msub.xw vf5, vf10, vf20"}, {MINI(xw, 5, 10, 20), "mini.xw vf5, vf10, vf20"}, {OPMSUB(5, 10, 20), "opmsub.xyz vf5, vf10, vf20"},
        {ADDAbc(xyzw, 14, 25, lane_x), "addax.xyzw ACC, vf14, vf25x"}, {ADDAbc(xyzw, 14, 25, lane_y), "adday.xyzw ACC, vf14, vf25y"}, {ADDAbc(xyzw, 14, 25, lane_z), "addaz.xyzw ACC, vf14, vf25z"}, {ADDAbc(xyzw, 14, 25, lane_w), "addaw.xyzw ACC, vf14, vf25w"},
        {SUBAbc(xyzw, 14, 25, lane_x), "subax.xyzw ACC, vf14, vf25x"}, {SUBAbc(xyzw, 14, 25, lane_y), "subay.xyzw ACC, vf14, vf25y"}, {SUBAbc(xyzw, 14, 25, lane_z), "subaz.xyzw ACC, vf14, vf25z"}, {SUBAbc(xyzw, 14, 25, lane_w), "subaw.xyzw ACC, vf14, vf25w"},
        {MADDAbc(xyzw, 14, 25, lane_x), "maddax.xyzw ACC, vf14, vf25x"}, {MADDAbc(xyzw, 14, 25, lane_y), "madday.xyzw ACC, vf14, vf25y"}, {MADDAbc(xyzw, 14, 25, lane_z), "maddaz.xyzw ACC, vf14, vf25z"}, {MADDAbc(xyzw, 14, 25, lane_w), "maddaw.xyzw ACC, vf14, vf25w"},
        {MSUBAbc(xyzw, 14, 25, lane_x), "msubax.xyzw ACC, vf14, vf25x"}, {MSUBAbc(xyzw, 14, 25, lane_y), "msubay.xyzw ACC, vf14, vf25y"}, {MSUBAbc(xyzw, 14, 25, lane_z), "msubaz.xyzw ACC, vf14, vf25z"}, {MSUBAbc(xyzw, 14, 25, lane_w), "msubaw.xyzw ACC, vf14, vf25w"},
        {ITOF0(xz, 9, 18), "itof0.xz vf9, vf18"}, {ITOF4(xz, 9, 18), "itof4.xz vf9, vf18"}, {ITOF12(xz, 9, 18), "itof12.xz vf9, vf18"}, {ITOF15(xz, 9, 18), "itof15.xz vf9, vf18"},
        {FTOI0(xz, 9, 18), "ftoi0.xz vf9, vf18"}, {FTOI4(xz, 9, 18), "ftoi4.xz vf9, vf18"}, {FTOI12(xz, 9, 18), "ftoi12.xz vf9, vf18"}, {FTOI15(xz, 9, 18), "ftoi15.xz vf9, vf18"},
        {MULAbc(xyzw, 14, 25, lane_x), "mulax.xyzw ACC, vf14, vf25x"}, {MULAbc(xyzw, 14, 25, lane_y), "mulay.xyzw ACC, vf14, vf25y"}, {MULAbc(xyzw, 14, 25, lane_z), "mulaz.xyzw ACC, vf14, vf25z"}, {MULAbc(xyzw, 14, 25, lane_w), "mulaw.xyzw ACC, vf14, vf25w"},
        {MULAq(yz, 17), "mulaq.yz ACC, vf17, Q"}, {ABS(yz, 17, 6), "abs.yz vf17, vf6"}, {MULAi(yz, 17), "mulai.yz ACC, vf17, I"}, {CLIP(17, 6), "clip vf17, vf6w"},
        {ADDAq(yz, 17), "addaq.yz ACC, vf17, Q"}, {MADDAq(yz, 17), "maddaq.yz ACC, vf17, Q"}, {ADDAi(yz, 17), "addai.yz ACC, vf17, I"}, {MADDAi(yz, 17), "maddai.yz ACC, vf17, I"},
        {SUBAq(yz, 17), "subaq.yz ACC, vf17, Q"}, {MSUBAq(yz, 17), "msubaq.yz ACC, vf17, Q"}, {SUBAi(yz, 17), "subai.yz ACC, vf17, I"}, {MSUBAi(yz, 17), "msubai.yz ACC, vf17, I"},
        {ADDA(yz, 17, 6), "adda.yz ACC, vf17, vf6"}, {MADDA(yz, 17, 6), "madda.yz ACC, vf17, vf6"}, {MULA(yz, 17, 6), "mula.yz ACC, vf17, vf6"},
        {SUBA(yz, 17, 6), "suba.yz ACC, vf17, vf6"}, {MSUBA(yz, 17, 6), "msuba.yz ACC, vf17, vf6"}, {OPMULA(17, 6), "opmula.xyz ACC, vf17, vf6"},
    };
    return cases;
}
const std::vector<LowerCase>& lower_cases() {
    static const std::vector<LowerCase> cases = {
        {LNOP, "nop"},
        {LQ(xyzw, 21, 1023, 10), "lq.xyzw vf21, 1023(vi10)"}, {SQ(xyz, 21, -1024, 10), "sq.xyz vf21, -1024(vi10)"}, {ILW(x, 5, -1, 10), "ilw.x vi5, -1(vi10)"}, {ISW(w, 5, 7, 10), "isw.w vi5, 7(vi10)"},
        {IADDIU(5, 10, 0x7FFF), "iaddiu vi5, vi10, 32767"}, {ISUBIU(5, 10, 0x4800), "isubiu vi5, vi10, 18432"},
        {FCEQ(0xABCDEF), "fceq vi1, 0xABCDEF"}, {FCSET(0xABCDEF), "fcset 0xABCDEF"}, {FCAND(0xABCDEF), "fcand vi1, 0xABCDEF"}, {FCOR(0xABCDEF), "fcor vi1, 0xABCDEF"},
        {FSEQ(5, 0xABC), "fseq vi5, 0xABC"}, {FSSET(0xABC), "fsset 0xABC"}, {FSAND(5, 0xABC), "fsand vi5, 0xABC"}, {FSOR(5, 0x7BC), "fsor vi5, 0x7BC"},
        {FMEQ(5, 10), "fmeq vi5, vi10"}, {FMAND(5, 10), "fmand vi5, vi10"}, {FMOR(5, 10), "fmor vi5, vi10"}, {FCGET(5), "fcget vi5"},
        {{B(-1).word | 0x010}, "b 0x188"}, {{BAL(15, -1).word | 0x7F0}, "bal vi15, 0x88"}, {JR(10), "jr vi10"}, {JALR(5, 10), "jalr vi5, vi10"},
        {{IBEQ(5, 10, -1).word | 1}, "ibeq vi5, vi10, 0x110"}, {{IBNE(5, 10, -1).word | 1}, "ibne vi5, vi10, 0x110"}, {{IBLTZ(10, -1).word | 1}, "ibltz vi10, 0x110"}, {{IBGTZ(10, -1).word | 1}, "ibgtz vi10, 0x110"},
        {{IBLEZ(10, -1).word | 1}, "iblez vi10, 0x110"}, {{IBGEZ(10, -1).word | 1}, "ibgez vi10, 0x110"},
        {IADD(3, 5, 10), "iadd vi3, vi5, vi10"}, {ISUB(3, 5, 10), "isub vi3, vi5, vi10"}, {IADDI(5, 10, -16), "iaddi vi5, vi10, -16"}, {IADDI(5, 10, 15), "iaddi vi5, vi10, 15"}, {IAND(3, 5, 10), "iand vi3, vi5, vi10"},
        {IOR(3, 5, 10), "ior vi3, vi5, vi10"},
        {MOVE(xz, 21, 9), "move.xz vf21, vf9"}, {MR32(xz, 21, 9), "mr32.xz vf21, vf9"}, {LQI(xz, 21, 10), "lqi.xz vf21, (vi10++)"}, {SQI(xz, 21, 10), "sqi.xz vf21, (vi10++)"}, {LQD(xz, 21, 10), "lqd.xz vf21, (--vi10)"},
        {SQD(xz, 21, 10), "sqd.xz vf21, (--vi10)"}, {DIV(21, lane_y, 9, lane_w), "div Q, vf21y, vf9w"}, {SQRT(9, lane_z), "sqrt Q, vf9z"}, {RSQRT(21, lane_w, 9, lane_x), "rsqrt Q, vf21w, vf9x"}, {WAITQ, "waitq"},
        {MTIR(5, 21, lane_z), "mtir vi5, vf21z"}, {MFIR(yw, 21, 10), "mfir.yw vf21, vi10"}, {ILWR(z, 5, 10), "ilwr.z vi5, (vi10)"}, {ISWR(z, 5, 10), "iswr.z vi5, (vi10)"},
        {RNEXT(xy, 21), "rnext.xy vf21, R"}, {RGET(xy, 21), "rget.xy vf21, R"}, {RINIT(21, lane_y), "rinit R, vf21y"}, {RXOR(21, lane_y), "rxor R, vf21y"},
        {MFP(xy, 21), "mfp.xy vf21, P"}, {XTOP(5), "xtop vi5"}, {XITOP(5), "xitop vi5"}, {XGKICK(10), "xgkick vi10"},
        {ESADD(21), "esadd P, vf21"}, {ERSADD(21), "ersadd P, vf21"}, {ELENG(21), "eleng P, vf21"}, {ERLENG(21), "erleng P, vf21"}, {EATANxy(21), "eatanxy P, vf21"}, {EATANxz(21), "eatanxz P, vf21"}, {ESUM(21), "esum P, vf21"},
        {ESQRT(21, lane_z), "esqrt P, vf21z"}, {ERSQRT(21, lane_z), "ersqrt P, vf21z"}, {ERCPR(21, lane_z), "ercpr P, vf21z"}, {WAITP, "waitp"}, {ESIN(21, lane_z), "esin P, vf21z"}, {EATAN(21, lane_z), "eatan P, vf21z"},
        {EEXP(21, lane_z), "eexp P, vf21z"},
    };
    return cases;
}

// At address 0x100, for the targets of the branches
void expect_text(uint32_t lower_word, uint32_t upper_word, const std::string& wanted) {
    const std::string got = vu::text(vu::decode(lower_word, upper_word), 0x100);
    ++nue_test::checks();
    if (got == wanted) return;
    ++nue_test::failures();
    std::printf("  FAIL %08X %08X: \"%s\", not \"%s\"\n", upper_word, lower_word, got.c_str(), wanted.c_str());
}

}  // namespace

TEST_CASE(every_instruction_by_its_word) {
    CHECK_EQ(upper_cases().size(), size_t(1 + 7 * 4 + 4 + 8 + 8 + 5 * 4 + 8 + 4 + 8 + 6));
    for (const UpperCase& c : upper_cases()) expect_text(LNOP.word, c.word.word, std::string(c.text) + " | nop");
    for (const LowerCase& c : lower_cases()) expect_text(c.word.word, NOP.word, std::string("nop | ") + c.text);
    expect_text(0x3F800000, (ADDi(x, 1, 2) | I_BIT | E_BIT).word, "[E] addi.x vf1, vf2, I | loi 0x3F800000");
    expect_text(LNOP.word, (NOP | M_BIT | D_BIT | T_BIT).word, "[M] [D] [T] nop | nop");
    // All that Lower can be was there, but for load_i and unknown
    std::set<vu::Lower> seen;
    for (const LowerCase& c : lower_cases()) seen.insert(vu::decode(c.word.word, NOP.word).lower);
    CHECK_EQ(seen.size(), size_t(vu::Lower::unknown) - 1);
}

// Every code of both words is one of the cases above or unknown: 28 + 20 + 47 of the upper half, 28 + 5 + 36 of the lower one
TEST_CASE(what_is_no_instruction) {
    unsigned upper = 0, lower = 0;
    for (uint32_t function = 0; function < 64; ++function) {
        for (uint32_t index = 0; index < 32; ++index) {
            if (function < 0x3C && index) continue;
            if (vu::decode(LNOP.word, function | index << 6 | 0x01E11000).upper != vu::Upper::unknown) ++upper;
            if (vu::decode(0x81E11000 | function | index << 6, NOP.word).lower != vu::Lower::unknown) ++lower;
        }
    }
    CHECK_EQ(upper, 28u + 20 + 47);
    CHECK_EQ(lower, 5u + 36);
    lower = 0;
    for (uint32_t code = 0; code < 128; ++code) if (code != 0x40 && vu::decode(code << 25, NOP.word).lower != vu::Lower::unknown) ++lower;
    CHECK_EQ(lower, 28u);
    expect_text(0x06000000, 0x30, "unknown 0x30 | unknown 0x6000000");
}

TEST_CASE(what_the_pipelines_are_asked) {
    const auto lower = [](LowerWord l) { return vu::decode(l.word, NOP.word); };
    const auto upper = [](UpperWord u) { return vu::decode(LNOP.word, u.word); };
    // Lanes: only those that are looked at
    vu::Instruction i = upper(ADDbc(xz, 3, 14, 25, lane_w));
    CHECK_EQ(i.reads.lanes(14), unsigned(xz));
    CHECK_EQ(i.reads.lanes(25), unsigned(w));
    CHECK_EQ(i.writes.lanes(3), unsigned(xz));
    i = upper(CLIP(14, 25));
    CHECK_EQ(i.reads.lanes(14), unsigned(xyz));
    CHECK_EQ(i.reads.lanes(25), unsigned(w));
    CHECK(!i.writes.vf[0] && !i.writes.vf[1]);
    i = upper(OPMULA(14, 25));
    CHECK_EQ(i.reads.lanes(14), unsigned(xyz));
    CHECK_EQ(i.reads.lanes(25), unsigned(xyz));
    CHECK(i.to_acc && i.fd == 0);
    i = upper(MULi(y, 3, 14));
    CHECK_EQ(i.reads.lanes(14), unsigned(y));
    CHECK(i.reads.lanes(0) == 0 && i.reads.vf[1] == 0);
    i = lower(MR32(xw, 3, 14));                                  // x from y, w from x
    CHECK_EQ(i.reads.lanes(14), unsigned(xy));
    CHECK_EQ(i.writes.lanes(3), unsigned(xw));
    i = lower(DIV(14, lane_y, 25, lane_z));
    CHECK_EQ(i.reads.lanes(14), unsigned(y));
    CHECK_EQ(i.reads.lanes(25), unsigned(z));
    CHECK_EQ(lower(EATANxz(14)).reads.lanes(14), unsigned(xz));
    CHECK_EQ(lower(EATANxy(14)).reads.lanes(14), unsigned(xy));
    CHECK_EQ(lower(ESUM(14)).reads.lanes(14), unsigned(xyzw));
    CHECK_EQ(lower(ESIN(14, lane_y)).reads.lanes(14), unsigned(y));
    CHECK_EQ(lower(SQ(xy, 14, 0, 5)).reads.lanes(14), unsigned(xy));
    CHECK_EQ(lower(SQ(xy, 14, 0, 5)).reads.vi, 1u << 5);
    // vf0 and vi0 are always there
    i = upper(ADD(xyzw, 0, 0, 0));
    CHECK(!i.reads.vf[0] && !i.writes.vf[0]);
    CHECK_EQ(lower(IADD(0, 0, 0)).reads.vi, 0u);
    // Integer registers: loaded ones are waited for, calculated ones are late for a branch, those with a flag are neither
    i = lower(ILW(x, 5, 0, 6));
    CHECK(i.writes.vi == 1u << 5 && i.reads.vi == 1u << 6 && i.vi_written == 5 && !i.vi_late);
    i = lower(LQI(x, 9, 5));
    CHECK(i.writes.vi == 0 && i.vi_written == 5 && i.vi_late);
    i = lower(MTIR(5, 14, lane_w));
    CHECK(i.vi_written == 5 && i.vi_late && i.reads.lanes(14) == unsigned(w));
    i = lower(FMAND(5, 6));
    CHECK(i.vi_written == 5 && !i.vi_late && i.reads.vi == 1u << 6);
    i = lower(FCAND(1));
    CHECK(i.vi_written == 1 && !i.vi_late);
    // The other two pipelines, by ps2tek's table
    const struct { LowerWord word; unsigned q, p; } latencies[] = {
        {DIV(1, lane_x, 2, lane_x), 7, 0}, {SQRT(2, lane_x), 7, 0}, {RSQRT(1, lane_x, 2, lane_x), 13, 0}, {EATAN(1, lane_x), 0, 54}, {EATANxy(1), 0, 54}, {EATANxz(1), 0, 54}, {EEXP(1, lane_x), 0, 44}, {ELENG(1), 0, 18},
        {ERCPR(1, lane_x), 0, 12}, {ERLENG(1), 0, 24}, {ERSADD(1), 0, 18}, {ERSQRT(1, lane_x), 0, 18}, {ESADD(1), 0, 11}, {ESIN(1, lane_x), 0, 29}, {ESQRT(1, lane_x), 0, 12}, {ESUM(1), 0, 12}, {WAITQ, 0, 0}, {WAITP, 0, 0},
        {MFP(x, 1), 0, 0},
    };
    for (const auto& c : latencies) {
        i = lower(c.word);
        CHECK_EQ(unsigned(i.q_cycles), c.q);
        CHECK_EQ(unsigned(i.p_cycles), c.p);
        CHECK_EQ(i.waits_q, c.q != 0 || i.lower == vu::Lower::waitq);
        CHECK_EQ(i.waits_p, c.p != 0 || i.lower == vu::Lower::waitp);
    }
    // Two halves with one register
    CHECK(vu::decode(SQ(xyzw, 3, 0, 0).word, ADD(x, 3, 1, 2).word).conflict);
    CHECK(vu::decode(LQ(yzw, 3, 0, 0).word, ADD(x, 3, 1, 2).word).conflict);
    CHECK(!vu::decode(LQ(yzw, 1, 0, 0).word, ADD(x, 3, 1, 2).word).conflict);
    CHECK(!vu::decode(SQ(xyzw, 3, 0, 0).word, ADDA(x, 3, 2).word).conflict);
}

TEST_CASE(where_a_program_ends) {
    std::vector<uint8_t> code(0x1000);
    const auto put = [&](Program& p, uint32_t at) { std::memcpy(code.data() + at, p.words().data(), p.bytes()); };
    const auto reach = [&](uint32_t start) { return vu::reachable(code, start); };
    const auto is = [](const vu::Reach& r, uint32_t begin, uint32_t bytes, bool everything) { return r.begin == begin && r.bytes == bytes && r.everything == everything; };
    {   // Straight on: the pair after the E bit is the last
        Program p;
        p.nops(3);
        p.end();
        put(p, 0x100);
        CHECK(is(reach(0x100), 0x100, 5 * 8, false));
        CHECK(is(reach(0x110), 0x110, 3 * 8, false));
    }
    {   // Both ways of a branch, one of them backwards past the start, and what lies between is part of it
        Program p;
        const int before = p.here();
        p.end();
        const uint32_t start = p.bytes();
        const int beyond = p.label();
        p(IBNE(1, 2, before));
        p(NOP);
        p(B(beyond));
        p(NOP);
        p.nops(4);                                               // nobody comes here
        p.mark(beyond);
        p.end();
        put(p, 0x200);
        CHECK(is(reach(0x200 + start), 0x200, p.bytes(), false));
        CHECK(is(reach(0x200), 0x200, 2 * 8, false));
    }
    {   // A subroutine: jr comes back behind the call and its slot
        Program p;
        const int beyond = p.label();
        p(BAL(15, beyond));
        p(NOP);
        p.end();
        p.nops(3);
        p.mark(beyond);
        p(NOP);
        p(JR(15));
        p(NOP);
        put(p, 0x300);
        CHECK(is(reach(0x300), 0x300, p.bytes(), false));
        // Started in the subroutine, nobody knows where jr goes
        CHECK(is(reach(0x300 + 7 * 8), 0, 0x1000, true));
    }
    {   // A jump through a register that no call has filled
        Program p;
        p(JALR(15, 1));
        p(NOP);
        p.end();
        put(p, 0x400);
        CHECK(is(reach(0x400), 0, 0x1000, true));
    }
    {   // A branch in the slot of another: one instruction at the first target, then the second target
        Program p;
        const int first = p.label(), second = p.label();
        p(B(first));
        p(B(second));
        p.nops(2);
        p.mark(first);
        p.nops(6);
        p.mark(second);
        p.end();
        put(p, 0x500);
        CHECK(is(reach(0x500), 0x500, p.bytes(), false));
        CHECK(is(reach(0x500 + 4 * 8), 0x500 + 4 * 8, p.bytes() - 4 * 8, false));
    }
    {   // The memory begins again after its end
        Program p;
        p.nops(1);
        put(p, 0xFF8);
        Program q;
        q.end();
        put(q, 0);
        CHECK(is(reach(0xFF8), 0, 0x1000, false));
    }
}

TEST_MAIN_BEGIN
RUN(every_instruction_by_its_word);
RUN(what_is_no_instruction);
RUN(what_the_pipelines_are_asked);
RUN(where_a_program_ends);
TEST_MAIN_END
