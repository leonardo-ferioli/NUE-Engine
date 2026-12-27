// The translators of the Emotion Engine's floating point by themselves (emit/fpu_r5900.cpp, emit/vu0*.cpp): that no word of the processor's table is left without a translation, that the assembler of the tests and the
// decoder mean the same by a name, the text for the cases that are not the plain call, and above all when the flags of the vector unit are worked out and when not. What the text does when it runs: test_ee_float,
// test_ee_float_vu0, test_ee_float_unit.
#include "emit/groups.hpp"

#include "ee_float_operations.hpp"
#include "nue_test.h"

#include <functional>
#include <set>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::recomp;
using namespace nue::legacy::mips::test;

namespace {
constexpr uint32_t kStart = 0x00100000;

// Everything that a Unit looks at, for a program with one function
struct Bench {
    Program program;
    Config config;
    Analysis analysis;
    Problems problems;
    explicit Bench(Profile profile = Profile::r5900) {
        program.profile = profile;
        program.sections.resize(1);
        program.sections[0].name = ".text";
        program.sections[0].address = kStart;
        program.sections[0].code = true;
        analysis.functions.resize(1);
        analysis.functions[0].address = kStart;
        analysis.functions[0].size = 4;
    }
    explicit Bench(const std::function<void(Assembler&)>& write) : Bench() {
        Assembler a(kStart);
        write(a);
        program.sections[0].bytes = a.finish();
        analysis.functions[0].size = uint32_t(program.sections[0].bytes.size());
    }
    Instruction at(uint32_t n) const {
        uint32_t word = 0;
        for (uint32_t k = 0; k < 4; ++k) word |= uint32_t(program.sections[0].bytes[4 * n + k]) << 8 * k;
        return decode(program.profile, kStart + 4 * n, word);
    }
    // The text of one instruction, or "none" when neither of the two groups knows it
    std::string text(const Instruction& i) {
        std::string out;
        Unit unit(program, config, analysis, 0, out, problems);
        const bool known = i.valid && (emit_fpu_r5900(unit, i) || emit_vu0(unit, i));
        CHECK(problems.list().empty());
        return known ? out : "none";
    }
    std::string text(uint32_t word) { return text(decode(program.profile, kStart, word)); }
    std::string condition(uint32_t word) {
        std::string out, value = "none";
        Unit unit(program, config, analysis, 0, out, problems);
        const Instruction i = decode(program.profile, kStart, word);
        if (i.valid && (condition_fpu(unit, i, &value) || condition_vu0(unit, i, &value))) CHECK(out.empty());
        return value;
    }
    // Whether the text of the n-th instruction works out all of its flags
    bool flags(uint32_t n) {
        const std::string s = text(at(n));
        const bool all = s.find(", true>(") != std::string::npos, some = s.find(", false>(") != std::string::npos;
        if (all == some) std::printf("  no flags here: %s\n", s.c_str());
        CHECK(all != some);
        return all;
    }
};
void expect(const std::function<void(Assembler&)>& append, const char* wanted) {
    Bench b(append);
    const std::string got = b.text(b.at(0));
    CHECK_STR(got.c_str(), wanted);
}
uint32_t with_registers(uint32_t registers) { return (registers & 1 ? 3u << 11 : 0) | (registers & 2 ? 5u << 16 : 0) | (registers & 4 ? 2u << 6 : 0); }
}  // namespace

// Every format, function and register of coprocessor 1. What the decoder takes from the tables of other processors is not one of this one's instructions, and is not translated.
TEST_CASE(no_word_of_coprocessor_1_is_left) {
    Bench b;
    std::set<RabbitizerInstrId> known, foreign;
    for (uint32_t format = 0; format < 32; ++format) for (uint32_t function = 0; function < 64; ++function) for (uint32_t registers = 0; registers < 8; ++registers) {
        const uint32_t word = 0x11u << 26 | format << 21 | with_registers(registers) | function;
        const Instruction i = decode(Profile::r5900, kStart, word);
        if (!i.valid) continue;
        if (format == 8) {                                                      // the branches: `ft` is which one, and the rest a distance
            CHECK(b.condition(word) != "none");
            continue;
        }
        const bool translated = b.text(word) != "none";
        (translated ? known : foreign).insert(i.id);
        const bool theirs = format == 1 || format == 5                                                                              // dmfc1, dmtc1
                            || (format == 16 && ((function >= 0x08 && function <= 0x0F) || function == 0x21 || function == 0x25 || function == 0x31 || function == 0x33 || function == 0x35 || function >= 0x37))
                            || (format == 20 && function == 0x21);                                                                  // cvt.d.w
        if (translated == theirs) std::printf("  %08X: %s\n", unsigned(word), i.text().c_str());
        CHECK(translated != theirs);
    }
    // 4 moves, and by the processor's table 8 + 1 + 3 + 4 + 1 + 2 + 4 for singles, 1 for words
    CHECK_EQ(known.size(), size_t(4 + 23 + 1));
    for (uint32_t which = 0; which < 4; ++which) CHECK(b.condition(0x45000004u | which << 16) != "none");
    CHECK(b.text(0x31u << 26 | 4u << 21 | 3u << 16) != "none");                  // lwc1, swc1
    CHECK(b.text(0x39u << 26 | 4u << 21 | 3u << 16) != "none");
}

// Every place in both tables of coprocessor 2, with registers and with register 0, for a few fields of lanes; the moves; the branches.
TEST_CASE(no_word_of_coprocessor_2_is_left) {
    Bench b;
    std::set<RabbitizerInstrId> known;
    unsigned untranslated = 0;
    const auto look = [&](uint32_t word) {
        const Instruction i = decode(Profile::r5900, kStart, word);
        if (!i.valid) return;
        known.insert(i.id);
        if ((i.rs() == 8 ? b.condition(word) : b.text(word)) != "none") return;
        ++untranslated;
        std::printf("  %08X: %s\n", unsigned(word), i.text().c_str());
    };
    for (uint32_t low = 0; low < 2048; ++low) for (const uint32_t dest : {0u, 1u, 2u, 4u, 8u, 9u, 14u, 15u}) for (uint32_t registers = 0; registers < 4; ++registers) {
        look(0x12u << 26 | 1u << 25 | dest << 21 | with_registers(registers) | low);                                               // low: the function, and the sa field whole
    }
    CHECK_EQ(known.size(), size_t(48 + 5 + 2 + 49 + 10 + 8 + 4));                // the first table: vectors, integers, programs; the second: vectors, the unit's memory and the divider, vilwr and viswr, R
    for (uint32_t format = 0; format < 16; ++format) for (uint32_t rt = 0; rt < 32; ++rt) for (uint32_t number = 0; number < 32; ++number) for (uint32_t wait = 0; wait < 2; ++wait) {
        look(0x12u << 26 | format << 21 | rt << 16 | number << 11 | wait);
    }
    CHECK_EQ(known.size(), size_t(126 + 8 + 4));                                  // four moves, with .i and without; four branches
    look(0x36u << 26 | 4u << 21 | 3u << 16);
    look(0x3Eu << 26 | 4u << 21 | 3u << 16);
    CHECK_EQ(known.size(), size_t(140));
    CHECK_EQ(untranslated, 0u);
}

// The assembler of the tests and the decoder know the same instructions by the same names.
TEST_CASE(names) {
    const auto named = [](const std::function<void(Assembler&)>& append, std::string wanted) {
        Bench b(append);
        const Instruction i = b.at(0);
        CHECK(i.valid);
        std::string name = i.text();
        name.resize(name.find(' ') == std::string::npos ? name.size() : name.find(' '));
        if (i.op() == 0x12) name.resize(name.find('.') == std::string::npos ? name.size() : name.find('.'));                      // .xyzw, .ni
        for (char& c : name) if (c == '.') c = '_';
        CHECK_STR(name.c_str(), wanted.c_str());
    };
    for (const FloatOperation& o : kFloatOperations) {
        if (o.form == FloatForm::root) continue;                                 // its table calls sqrt.s "c1 <number>"
        std::string name = o.name;
        named([&](Assembler& a) { o.append(a, 4, 5, 6); }, name);
    }
#define NUE_THREE(name) named([](Assembler& a) { vu0::name(a, vu0::xyz, 4, 5, 6); }, #name);
#define NUE_PAIR(name) named([](Assembler& a) { vu0::name(a, vu0::xz, 5, 6); }, #name);
#define NUE_ONE(name) named([](Assembler& a) { vu0::name(a, vu0::yw, 5); }, #name);
#define NUE_SUMS(name) \
    NUE_THREE(name##x) NUE_THREE(name##y) NUE_THREE(name##z) NUE_THREE(name##w) NUE_THREE(name) NUE_PAIR(name##q) NUE_PAIR(name##i) \
    NUE_PAIR(name##ax) NUE_PAIR(name##ay) NUE_PAIR(name##az) NUE_PAIR(name##aw) NUE_PAIR(name##a) NUE_ONE(name##aq) NUE_ONE(name##ai)
    NUE_SUMS(vadd) NUE_SUMS(vsub) NUE_SUMS(vmadd) NUE_SUMS(vmsub) NUE_SUMS(vmul)
    NUE_THREE(vmaxx) NUE_THREE(vmaxy) NUE_THREE(vmaxz) NUE_THREE(vmaxw) NUE_THREE(vmax) NUE_PAIR(vmaxi)
    NUE_THREE(vminix) NUE_THREE(vminiy) NUE_THREE(vminiz) NUE_THREE(vminiw) NUE_THREE(vmini) NUE_PAIR(vminii)
    NUE_PAIR(vitof0) NUE_PAIR(vitof4) NUE_PAIR(vitof12) NUE_PAIR(vitof15) NUE_PAIR(vftoi0) NUE_PAIR(vftoi4) NUE_PAIR(vftoi12) NUE_PAIR(vftoi15)
    NUE_PAIR(vabs) NUE_PAIR(vmove) NUE_PAIR(vmr32) NUE_PAIR(vmfir) NUE_PAIR(vlqi) NUE_PAIR(vsqi) NUE_PAIR(vlqd) NUE_PAIR(vsqd) NUE_ONE(vrnext) NUE_ONE(vrget)
#undef NUE_THREE
#undef NUE_PAIR
#undef NUE_ONE
#undef NUE_SUMS
    named([](Assembler& a) { vu0::vopmsub(a, 4, 5, 6); }, "vopmsub");
    named([](Assembler& a) { vu0::vopmula(a, 5, 6); }, "vopmula");
    named([](Assembler& a) { vu0::vclipw(a, 5, 6); }, "vclipw");
    named([](Assembler& a) { vu0::vnop(a); }, "vnop");
    named([](Assembler& a) { vu0::vwaitq(a); }, "vwaitq");
    named([](Assembler& a) { vu0::vdiv(a, 5, vu0::Y, 6, vu0::W); }, "vdiv");
    named([](Assembler& a) { vu0::vsqrt(a, 6, vu0::W); }, "vsqrt");
    named([](Assembler& a) { vu0::vrsqrt(a, 5, vu0::Y, 6, vu0::W); }, "vrsqrt");
    named([](Assembler& a) { vu0::vmtir(a, 4, 5, vu0::Z); }, "vmtir");
    named([](Assembler& a) { vu0::vrinit(a, 5, vu0::Z); }, "vrinit");
    named([](Assembler& a) { vu0::vrxor(a, 5, vu0::Z); }, "vrxor");
    named([](Assembler& a) { vu0::vilwr(a, vu0::z, 5, 6); }, "vilwr");
    named([](Assembler& a) { vu0::viswr(a, vu0::y, 5, 6); }, "viswr");
    named([](Assembler& a) { vu0::viadd(a, 4, 5, 6); }, "viadd");
    named([](Assembler& a) { vu0::visub(a, 4, 5, 6); }, "visub");
    named([](Assembler& a) { vu0::viaddi(a, 4, 5, -3); }, "viaddi");
    named([](Assembler& a) { vu0::viand(a, 4, 5, 6); }, "viand");
    named([](Assembler& a) { vu0::vior(a, 4, 5, 6); }, "vior");
    named([](Assembler& a) { vu0::vcallms(a, 0x100); }, "vcallms");
    named([](Assembler& a) { vu0::vcallmsr(a); }, "vcallmsr");
    named([](Assembler& a) { vu0::qmfc2(a, t0, 5); }, "qmfc2");
    named([](Assembler& a) { vu0::qmtc2(a, t0, 5, vu0::wait); }, "qmtc2");
    named([](Assembler& a) { vu0::cfc2(a, t0, 5, vu0::wait); }, "cfc2");
    named([](Assembler& a) { vu0::ctc2(a, t0, 5); }, "ctc2");
    named([](Assembler& a) { vu0::lqc2(a, 5, 16, a0); }, "lqc2");
    named([](Assembler& a) { vu0::sqc2(a, 5, 16, a0); }, "sqc2");
}

TEST_CASE(texts_of_coprocessor_1) {
    expect([](Assembler& a) { cop1::add_s(a, 0, 1, 2); }, "    ctx.f[0].u32 = ops::ee_float::add_s(ctx.fcr31, ctx.f[1].u32, ctx.f[2].u32);\n");
    expect([](Assembler& a) { cop1::sqrt_s(a, 3, 12); }, "    ctx.f[3].u32 = ops::ee_float::sqrt_s(ctx.fcr31, ctx.f[12].u32);\n");
    expect([](Assembler& a) { cop1::madd_s(a, 0, 1, 2); }, "    ctx.f[0].u32 = ops::ee_float::madd_s(ctx.fcr31, ctx.acc.u32, ctx.acc_over, ctx.f[1].u32, ctx.f[2].u32);\n");
    expect([](Assembler& a) { cop1::mula_s(a, 1, 2); }, "    ctx.acc.u32 = ops::ee_float::mula_s(ctx.fcr31, ctx.acc_over, ctx.f[1].u32, ctx.f[2].u32);\n");
    expect([](Assembler& a) { cop1::msuba_s(a, 1, 2); }, "    ctx.acc.u32 = ops::ee_float::msuba_s(ctx.fcr31, ctx.acc.u32, ctx.acc_over, ctx.f[1].u32, ctx.f[2].u32);\n");
    expect([](Assembler& a) { cop1::mov_s(a, 4, 5); }, "    ctx.f[4].u32 = ctx.f[5].u32;\n");
    expect([](Assembler& a) { cop1::cvt_w_s(a, 4, 5); }, "    ctx.f[4].u32 = ops::ee_float::to_int<0>(ctx.f[5].u32);\n");
    expect([](Assembler& a) { cop1::cvt_s_w(a, 4, 5); }, "    ctx.f[4].u32 = ops::ee_float::from_int<0>(ctx.f[5].u32);\n");
    expect([](Assembler& a) { cop1::c_le_s(a, 4, 5); }, "    ops::ee_float::condition(ctx.fcr31, ops::ee_float::less_or_equal(ctx.f[4].u32, ctx.f[5].u32));\n");
    expect([](Assembler& a) { a.mfc1(v0, 5); }, "    set32(ctx.r[2], ctx.f[5].u32);\n");
    expect([](Assembler& a) { a.mfc1(zero, 5); }, "");
    expect([](Assembler& a) { a.mtc1(zero, 5); }, "    ctx.f[5].u32 = 0u;\n");
    expect([](Assembler& a) { a.cfc1(v0, 31); }, "    set32(ctx.r[2], ops::ee_float::control(ctx.fcr31, 31));\n");
    expect([](Assembler& a) { a.ctc1(a0, 31); }, "    ctx.fcr31 = lo32(ctx.r[4]) & ops::ee_float::kWritable;\n");
    expect([](Assembler& a) { a.ctc1(a0, 0); }, "");
    expect([](Assembler& a) { a.lwc1(2, 8, sp); }, "    ctx.f[2].u32 = MIPS_RAM_LOAD_U32(lo32(ctx.r[29]) + 0x8u);\n");
    expect([](Assembler& a) { a.swc1(2, 8, a0); }, "    MIPS_STORE_U32(lo32(ctx.r[4]) + 0x8u, ctx.f[2].u32);\n");
}

TEST_CASE(texts_of_coprocessor_2) {
    expect([](Assembler& a) { vu0::vaddx(a, vu0::xyz, 3, 1, 2); }, "    ops::vu0::put<14>(ctx.vf[3], ops::vu0::add<14, true>(ctx, ctx.vf[1], ops::vu0::all(ctx.vf[2].u32[0])));\n");
    expect([](Assembler& a) { vu0::vmsubq(a, vu0::w, 3, 1); }, "    ops::vu0::put<1>(ctx.vf[3], ops::vu0::msub<1, true>(ctx, ctx.vf[1], ops::vu0::all(ctx.vu_q.u32)));\n");
    expect([](Assembler& a) { vu0::vmaddai(a, vu0::xyzw, 1); }, "    ops::vu0::put_acc<15>(ctx, ops::vu0::madd<15, true>(ctx, ctx.vf[1], ops::vu0::all(ctx.vu_i.u32)));\n");
    expect([](Assembler& a) { vu0::vsub(a, vu0::xyzw, 0, 1, 2); }, "    ops::vu0::sub<15, true>(ctx, ctx.vf[1], ctx.vf[2]);\n");                     // for its flags
    expect([](Assembler& a) { vu0::vopmsub(a, 3, 1, 2); }, "    ops::vu0::put<14>(ctx.vf[3], ops::vu0::opmsub<14, true>(ctx, ctx.vf[1], ctx.vf[2]));\n");
    expect([](Assembler& a) { vu0::vopmula(a, 1, 2); }, "    ops::vu0::put_acc<14>(ctx, ops::vu0::opmula<14, true>(ctx, ctx.vf[1], ctx.vf[2]));\n");
    expect([](Assembler& a) { vu0::vmaxw(a, vu0::x, 3, 1, 2); }, "    ops::vu0::put<8>(ctx.vf[3], ops::vu0::maximum(ctx.vf[1], ops::vu0::all(ctx.vf[2].u32[3])));\n");
    expect([](Assembler& a) { vu0::vminii(a, vu0::x, 0, 1); }, "");
    expect([](Assembler& a) { vu0::vftoi12(a, vu0::xyzw, 3, 1); }, "    ops::vu0::put<15>(ctx.vf[3], ops::vu0::to_int<12>(ctx.vf[1]));\n");
    expect([](Assembler& a) { vu0::vmove(a, vu0::xyzw, 3, 1); }, "    ops::vu0::put<15>(ctx.vf[3], ctx.vf[1]);\n");
    expect([](Assembler& a) { vu0::vdiv(a, 0, vu0::W, 9, vu0::Z); }, "    ops::vu0::div(ctx, ctx.vf[0].u32[3], ctx.vf[9].u32[2]);\n");
    expect([](Assembler& a) { vu0::vclipw(a, 1, 2); }, "    ctx.vu_clip = ops::ee_float::clip(ctx.vu_clip, ctx.vf[1].u32, ctx.vf[2].u32[3]);\n");
    expect([](Assembler& a) { vu0::vnop(a); }, "");
    expect([](Assembler& a) { vu0::vwaitq(a); }, "");
    expect([](Assembler& a) { vu0::vrnext(a, vu0::xy, 3); }, "    ctx.vu_r = ops::ee_float::random_next(ctx.vu_r);\n    ops::vu0::put<12>(ctx.vf[3], ops::vu0::all(ctx.vu_r));\n");
    expect([](Assembler& a) { vu0::viaddi(a, 3, 4, -5); }, "    ctx.vi[3] = uint16_t(ctx.vi[4] + -5);\n");
    expect([](Assembler& a) { vu0::viadd(a, 0, 4, 5); }, "");
    expect([](Assembler& a) { vu0::vsqi(a, vu0::xy, 3, 5); }, "    ops::vu0::sqi<MIPS_MEMORY, 12>(ctx, base, 0x00100000u, 3, 5);\n");
    expect([](Assembler& a) { vu0::qmtc2(a, zero, 5); }, "    ctx.vf[5] = ops::vu0::to_vector(Reg128{});\n");
    expect([](Assembler& a) { vu0::qmtc2(a, a0, 0); }, "");
    expect([](Assembler& a) { vu0::qmfc2(a, v0, 7, vu0::wait); }, "    MIPS_VU0_WAIT(0x00100000u);\n    ctx.r[2] = ops::vu0::to_general(ctx.vf[7]);\n");
    expect([](Assembler& a) { vu0::cfc2(a, zero, 1, vu0::wait); }, "    MIPS_VU0_WAIT(0x00100000u);\n");
    expect([](Assembler& a) { vu0::cfc2(a, zero, vu0::kRunning); }, "    (void)(MIPS_VU0_READ_CONTROL(0x00100000u, 29));\n");
    expect([](Assembler& a) { vu0::ctc2(a, a0, vu0::kStatus); }, "    ctx.vu_status = (ctx.vu_status & 0x3Fu) | (lo32(ctx.r[4]) & 0xFC0u);\n");
    expect([](Assembler& a) { vu0::ctc2(a, a0, vu0::kMac); }, "");
    expect([](Assembler& a) { vu0::ctc2(a, a0, vu0::kStart1); }, "    MIPS_VU0_WRITE_CONTROL(0x00100000u, 31, lo32(ctx.r[4]));\n");
    expect([](Assembler& a) { vu0::vcallms(a, 0x1238); }, "    MIPS_VU0_START(0x00100000u, 0x1238u);\n");
    expect([](Assembler& a) { vu0::vcallmsr(a); }, "    MIPS_VU0_START(0x00100000u, ctx.vu_cmsar0 * 8u);\n");
    expect([](Assembler& a) { vu0::lqc2(a, 5, 16, sp); }, "    ctx.vf[5] = ops::vu0::to_vector(MIPS_RAM_LOAD_U128(lo32(ctx.r[29]) + 0x10u));\n");
    expect([](Assembler& a) { vu0::lqc2(a, 0, 0, a0); }, "    (void)(MIPS_LOAD_U128(lo32(ctx.r[4])));\n");
    expect([](Assembler& a) { vu0::sqc2(a, 5, 0, a0); }, "    MIPS_STORE_U128(lo32(ctx.r[4]), ops::vu0::to_general(ctx.vf[5]));\n");
    Bench b;
    CHECK_STR(b.condition(0x49000004).c_str(), "(MIPS_VU0_READ_CONTROL(0x00100000u, 29) & 0x100u) == 0");                                          // bc2f
    CHECK_STR(b.condition(0x49010004).c_str(), "(MIPS_VU0_READ_CONTROL(0x00100000u, 29) & 0x100u) != 0");                                          // bc2t
}

// ---------------------------------------------------------------------------------------------------- who reads the flags
static void sum(Assembler& a) { vu0::vadd(a, vu0::xyzw, 3, 1, 2); }
static void product(Assembler& a) { vu0::vmula(a, vu0::xyz, 1, 2); }
static void leave(Assembler& a) { a.jr(ra); a.nop(); }

TEST_CASE(flags_in_a_line) {
    // What stands between two operations: with it, does anybody see the flags of the first?
    const struct { const char* what; bool seen; void (*between)(Assembler& a); } cases[] = {
        {"nothing", false, [](Assembler&) {}},
        {"moves, memory, whole numbers", false, [](Assembler& a) { vu0::lqc2(a, 4, 0, a0); vu0::sqc2(a, 4, 0, a1); a.addiu(a0, a0, 16); vu0::qmfc2(a, t0, 3); vu0::qmtc2(a, t0, 3); a.lw(t0, 0, a0); }},
        {"operations without these flags", false, [](Assembler& a) { vu0::vmax(a, vu0::xyzw, 3, 1, 2); vu0::vminii(a, vu0::xyzw, 3, 1); vu0::vabs(a, vu0::x, 3, 1); vu0::vftoi4(a, vu0::x, 3, 1); vu0::vclipw(a, 1, 2);
                                                                         vu0::vdiv(a, 0, vu0::W, 1, vu0::X); vu0::vwaitq(a); vu0::vnop(a); vu0::vmove(a, vu0::x, 3, 1); vu0::vlqi(a, vu0::xyzw, 3, 1); vu0::viadd(a, 1, 2, 3); }},
        {"cfc2 of the clip flags, of Q", false, [](Assembler& a) { vu0::cfc2(a, t0, vu0::kClip); vu0::cfc2(a, t0, vu0::kQ); vu0::cfc2(a, t0, 5); }},
        {"ctc2 to status, to I", false, [](Assembler& a) { vu0::ctc2(a, zero, vu0::kStatus); vu0::ctc2(a, t0, vu0::kI); }},
        {"coprocessor 1", false, [](Assembler& a) { cop1::add_s(a, 1, 2, 3); a.cfc1(t0, 31); }},
        {"cfc2 of status", true, [](Assembler& a) { vu0::cfc2(a, t0, vu0::kStatus); }},
        {"cfc2 of MAC", true, [](Assembler& a) { vu0::cfc2(a, t0, vu0::kMac); }},
        {"a wait", true, [](Assembler& a) { vu0::cfc2(a, zero, 1, vu0::wait); }},
        {"a program of the unit", true, [](Assembler& a) { vu0::vcallms(a, 0); }},
        {"a program where the register says", true, [](Assembler& a) { vu0::vcallmsr(a); }},
        {"a program of unit 1", true, [](Assembler& a) { vu0::ctc2(a, t0, vu0::kStart1); }},
        {"a system call", true, [](Assembler& a) { a.syscall(); }},
        {"an addition that may raise", true, [](Assembler& a) { a.add(t0, t1, t2); }},
    };
    for (const auto& c : cases) {
        Bench b([&](Assembler& a) { sum(a); c.between(a); product(a); leave(a); });
        if (b.flags(0) != c.seen) std::printf("  %s\n", c.what);
        CHECK(b.flags(0) == c.seen);
        // The second one is seen: the function ends.
        CHECK(b.flags(uint32_t(b.program.sections[0].bytes.size() / 4) - 3));
    }
    // A hook is code of the port, which may look
    Bench b([](Assembler& a) { sum(a); a.nop(); product(a); leave(a); });
    CHECK(!b.flags(0));
    b.config.hooks[kStart + 4] = "look(ctx);";
    CHECK(b.flags(0));
}

TEST_CASE(flags_and_branches) {
    // Two ways: both replace, or one reads, or one leaves
    enum Way { replaces, reads, leaves };
    for (const Way way : {replaces, reads, leaves}) for (const bool likely : {false, true}) {
        Bench b([&](Assembler& a) {
            auto other = a.label();
            sum(a);                                                              // 0
            if (likely) a.beql(a0, zero, other); else a.beq(a0, zero, other);
            a.nop();
            product(a);
            leave(a);
            a.bind(other);
            if (way == replaces) product(a);
            if (way == reads) vu0::cfc2(a, v0, vu0::kMac);
            leave(a);
        });
        CHECK(b.flags(0) == (way != replaces));
    }
    // The operation in the slot itself: it is behind the branch on both ways, of a likely branch only on the way to the target
    for (const bool likely : {false, true}) for (const bool at_target : {false, true}) {
        Bench b([&](Assembler& a) {
            auto other = a.label();
            if (likely) a.beql(a0, zero, other); else a.beq(a0, zero, other);
            sum(a);                                                              // 1
            if (!at_target) vu0::cfc2(a, v0, vu0::kStatus);
            product(a);
            leave(a);
            a.bind(other);
            if (at_target) vu0::cfc2(a, v0, vu0::kStatus);
            product(a);
            leave(a);
        });
        CHECK(b.flags(1) == (at_target || !likely));
        if (!at_target && likely) {                                              // as a label it is also reached from elsewhere, and goes on behind itself
            b.analysis.functions[0].labels.insert(kStart + 4);
            CHECK(b.flags(1));
        }
    }
    // Something in the slot that reads or replaces
    for (const bool reader : {false, true}) {
        Bench b([&](Assembler& a) {
            auto other = a.label();
            sum(a);                                                              // 0
            a.bne(a0, zero, other);
            if (reader) vu0::cfc2(a, v0, vu0::kMac); else product(a);
            leave(a);
            a.bind(other);
            leave(a);
        });
        CHECK(b.flags(0) == reader);
    }
    // A loop: what the last operation of a turn leaves is read, or not, at the top of the next
    for (const bool reader : {false, true}) {
        Bench b([&](Assembler& a) {
            auto top = a.bound();
            if (reader) vu0::cfc2(a, t0, vu0::kMac); else a.nop();
            sum(a);                                                              // 1
            product(a);                                                          // 2
            a.b(top);
            a.nop();
        });
        CHECK(!b.flags(1));
        CHECK(b.flags(2) == reader);                                             // an endless loop without a reader never shows them
    }
}

TEST_CASE(flags_that_leave_the_function) {
    const auto first = [](void (*rest)(Assembler& a)) { Bench b([&](Assembler& a) { sum(a); rest(a); }); return b.flags(0); };
    CHECK(first(leave));
    CHECK(first([](Assembler& a) { a.jal(0x00200000); a.nop(); product(a); leave(a); }));                         // a call
    CHECK(!first([](Assembler& a) { a.jal(0x00200000); product(a); leave(a); }));                                 // replaced in its slot
    CHECK(first([](Assembler& a) { a.j(0x00200000); a.nop(); }));                                                 // another function
    CHECK(first([](Assembler& a) { a.jalr(t9); a.nop(); product(a); leave(a); }));
    CHECK(first([](Assembler&) {}));                                                                              // the end: the next function follows
    // A jump table: when all of its targets are known and replace the flags, nobody sees them
    for (const bool known : {false, true}) for (const bool reader : {false, true}) {
        Bench b([&](Assembler& a) {
            sum(a);                                                              // 0
            a.jr(t0);                                                            // 1
            a.nop();
            product(a);                                                          // 3
            leave(a);
            if (reader) vu0::cfc2(a, v0, vu0::kMac);                             // 6
            product(a);
            leave(a);
        });
        if (known) {
            JumpTable t;
            t.jump = kStart + 4;
            t.targets = {kStart + 12, kStart + 24};
            b.analysis.functions[0].tables.push_back(t);
        }
        CHECK(b.flags(0) == (!known || reader));
    }
}

// These numbers mean something else on the other processors, or nothing.
TEST_CASE(other_processors) {
    for (const Profile profile : {Profile::r3000a, Profile::iop, Profile::vr4300, Profile::allegrex}) {
        Bench b(profile);
        CHECK(b.text(0x46020800u) == "none");                                     // add.s $f0, $f1, $f2
        CHECK(b.text(0x48820800u) == "none");                                     // mtc2
        CHECK(b.text(0xD8830000u) == "none");                                     // lqc2 $vf3, 0($a0)
        std::string value, out;
        Unit unit(b.program, b.config, b.analysis, 0, out, b.problems);
        CHECK(!condition_vu0(unit, decode(profile, kStart, 0x49000004), &value));
    }
}

TEST_MAIN_BEGIN
RUN(no_word_of_coprocessor_1_is_left);
RUN(no_word_of_coprocessor_2_is_left);
RUN(names);
RUN(texts_of_coprocessor_1);
RUN(texts_of_coprocessor_2);
RUN(flags_in_a_line);
RUN(flags_and_branches);
RUN(flags_that_leave_the_function);
RUN(other_processors);
TEST_MAIN_END
