// The text that the 64-bit emitter writes for scalar floating point, what it refuses and how it says so, and every number that fmov can hold.
#include "a64/emit/writer.hpp"
#include "a64_asm.hpp"
#include "nue_test.h"

#include <bit>
#include <cstdlib>

using namespace arm_test;
using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;

static constexpr uint32_t kCode = 0x1000;

// The lines of one word, and what was said about it.
struct Emitted { std::string text; std::vector<std::string> problems; };
static Emitted emitted(uint32_t word) {
    Unit unit;
    a64::Analysis analysis;
    a64::CodeFunction& f = analysis.functions[kCode];
    A64Asm a(kCode);
    a.word(word);
    f.ways[a.here()] = a64::Way::Return;
    a.ret();
    f.offset = kCode;
    f.size = a.here() - kCode;
    f.name = "f";
    Program& p = unit.program;
    p.name = "p";
    p.isa = Isa::A64;
    p.relocatable = true;
    std::vector<uint8_t> bytes(kCode);
    const std::vector<uint8_t> words = a.finish();
    bytes.insert(bytes.end(), words.begin(), words.end());
    p.segments = {{".text", 0, 0x2000, true, false, bytes}};
    unit.options.comments = false;
    const a64::Image image(p);
    a64::emit(unit, image, analysis, f);
    const std::string all = unit.code[kCode];
    const std::string head = "A64_FUNC(f) {\n    {\n        ", tail = "\n    }\n    {\n        return;\n    }\n}\n";
    const bool usual = all.size() > head.size() + tail.size() && all.compare(0, head.size(), head) == 0 && all.compare(all.size() - tail.size(), tail.size(), tail) == 0;
    return {usual ? all.substr(head.size(), all.size() - head.size() - tail.size()) : all, unit.problems};
}
static void is(uint32_t word, const char* text) {
    const Emitted e = emitted(word);
    CHECK_STR(e.text.c_str(), text);
    CHECK(e.problems.empty());
    for (const std::string& problem : e.problems) std::printf("  %08x: %s\n", word, problem.c_str());
}
static void refused(uint32_t word, const char* why) {
    const Emitted e = emitted(word);
    const bool said = e.problems.size() == 1 && e.problems[0].find(why) != std::string::npos;
    CHECK(said);
    CHECK(e.text.find("A64_STOP(Unimplemented") != std::string::npos);                                     // it stops where it would go wrong, and names the word
    if (!said) std::printf("  %08x: %s\n  %s\n", word, e.problems.empty() ? "nothing said" : e.problems[0].c_str(), e.text.c_str());
}

TEST_CASE(arithmetic) {
    is(0x1E222820, "c.v[0] = a64_v(a64_fadd_s(c, a64_s(c.v[1]), a64_s(c.v[2])));");                       // fadd s0, s1, s2
    is(0x1E7F3BDD, "c.v[29] = a64_v(a64_fsub_d(c, a64_d(c.v[30]), a64_d(c.v[31])));");                    // fsub d29, d30, d31
    is(0x1E620820, "c.v[0] = a64_v(a64_fmul_d(c, a64_d(c.v[1]), a64_d(c.v[2])));");
    is(0x1E228820, "c.v[0] = a64_v(a64_fnmul_s(c, a64_s(c.v[1]), a64_s(c.v[2])));");
    is(0x1E221820, "c.v[0] = a64_v(a64_fdiv_s(c, a64_s(c.v[1]), a64_s(c.v[2])));");
    is(0x1E224820, "c.v[0] = a64_v(a64_fmax_s(c, a64_s(c.v[1]), a64_s(c.v[2])));");
    is(0x1E225820, "c.v[0] = a64_v(a64_fmin_s(c, a64_s(c.v[1]), a64_s(c.v[2])));");
    is(0x1E226820, "c.v[0] = a64_v(a64_fmaxnm_s(c, a64_s(c.v[1]), a64_s(c.v[2])));");
    is(0x1E627820, "c.v[0] = a64_v(a64_fminnm_d(c, a64_d(c.v[1]), a64_d(c.v[2])));");
    is(0x1E61C020, "c.v[0] = a64_v(a64_fsqrt_d(c, a64_d(c.v[1])));");
    is(0x1E20C020, "c.v[0] = a64_v(a64_fabs_s(a64_s(c.v[1])));");
    is(0x1E614020, "c.v[0] = a64_v(a64_fneg_d(a64_d(c.v[1])));");
    is(0x1F020C20, "c.v[0] = a64_v(a64_fmadd_s(c, a64_s(c.v[1]), a64_s(c.v[2]), a64_s(c.v[3])));");       // fmadd s0, s1, s2, s3
    is(0x1F428C20, "c.v[0] = a64_v(a64_fmsub_d(c, a64_d(c.v[1]), a64_d(c.v[2]), a64_d(c.v[3])));");
    is(0x1F220C20, "c.v[0] = a64_v(a64_fnmadd_s(c, a64_s(c.v[1]), a64_s(c.v[2]), a64_s(c.v[3])));");
    is(0x1F628C20, "c.v[0] = a64_v(a64_fnmsub_d(c, a64_d(c.v[1]), a64_d(c.v[2]), a64_d(c.v[3])));");
}
TEST_CASE(conversions) {
    is(0x1E244020, "c.v[0] = a64_v(a64_frint_s(c, a64_s(c.v[1]), kA64ToNearest));");                      // frintn
    is(0x1E64C020, "c.v[0] = a64_v(a64_frint_d(c, a64_d(c.v[1]), kA64Up));");                             // frintp
    is(0x1E254020, "c.v[0] = a64_v(a64_frint_s(c, a64_s(c.v[1]), kA64Down));");                           // frintm
    is(0x1E25C020, "c.v[0] = a64_v(a64_frint_s(c, a64_s(c.v[1]), kA64TowardsZero));");                    // frintz
    is(0x1E264020, "c.v[0] = a64_v(a64_frint_s(c, a64_s(c.v[1]), kA64Away));");                           // frinta
    is(0x1E274020, "c.v[0] = a64_v(a64_frint_s(c, a64_s(c.v[1]), kA64ByModeExact));");                    // frintx
    is(0x1E27C020, "c.v[0] = a64_v(a64_frint_s(c, a64_s(c.v[1]), kA64ByMode));");                         // frinti
    is(0x1E22C020, "c.v[0] = a64_v(a64_fcvt_d_s(c, a64_s(c.v[1])));");                                    // fcvt d0, s1
    is(0x1E624020, "c.v[0] = a64_v(a64_fcvt_s_d(c, a64_d(c.v[1])));");
    is(0x1E23C020, "c.v[0] = a64_fcvt_h_s(c, a64_s(c.v[1]));");
    is(0x1E63C020, "c.v[0] = a64_fcvt_h_d(c, a64_d(c.v[1]));");
    is(0x1EE24020, "c.v[0] = a64_v(a64_fcvt_s_h(c, uint16_t(c.v[1])));");
    is(0x1EE2C020, "c.v[0] = a64_v(a64_fcvt_d_h(c, uint16_t(c.v[1])));");
    is(0x1E380020, "c.x[0] = a64_fcvts_s<32>(c, a64_s(c.v[1]), kA64TowardsZero);");                       // fcvtzs w0, s1
    is(0x9E790020, "c.x[0] = a64_fcvtu_d<64>(c, a64_d(c.v[1]), kA64TowardsZero);");                       // fcvtzu x0, d1
    is(0x1E200020, "c.x[0] = a64_fcvts_s<32>(c, a64_s(c.v[1]), kA64ToNearest);");
    is(0x1E290020, "c.x[0] = a64_fcvtu_s<32>(c, a64_s(c.v[1]), kA64Up);");
    is(0x1E300020, "c.x[0] = a64_fcvts_s<32>(c, a64_s(c.v[1]), kA64Down);");
    is(0x1E250020, "c.x[0] = a64_fcvtu_s<32>(c, a64_s(c.v[1]), kA64Away);");
    is(0x1E18F020, "c.x[0] = a64_fcvts_s<32>(c, a64_s(c.v[1]), kA64TowardsZero, 4);");                    // fcvtzs w0, s1, #4
    is(0x9E220020, "c.v[0] = a64_v(a64_scvtf_s<64>(c, c.x[1]));");                                        // scvtf s0, x1
    is(0x1E630020, "c.v[0] = a64_v(a64_ucvtf_d<32>(c, uint32_t(c.x[1])));");                              // ucvtf d0, w1
    is(0x1E43C020, "c.v[0] = a64_v(a64_ucvtf_d<32>(c, uint32_t(c.x[1]), 16));");                          // ucvtf d0, w1, #16
}
TEST_CASE(comparisons) {
    is(0x1E222020, "a64_fcmp_s(c, a64_s(c.v[1]), a64_s(c.v[2]));");
    is(0x1E602038, "a64_fcmpe_d(c, a64_d(c.v[1]), 0.0);");
    is(0x1E202028, "a64_fcmp_s(c, a64_s(c.v[1]), 0.0f);");
    is(0x1E220425, "if (c.z) a64_fcmp_s(c, a64_s(c.v[1]), a64_s(c.v[2])); else a64_set_flags(c, 5);");    // fccmp s1, s2, #5, eq
    is(0x1E62E43F, "a64_fcmpe_d(c, a64_d(c.v[1]), a64_d(c.v[2]));");                                      // fccmpe d1, d2, #15, al
    is(0x1E220C20, "c.v[0] = a64_v(c.z ? a64_s(c.v[1]) : a64_s(c.v[2]));");                               // fcsel s0, s1, s2, eq
    is(0x1E62FC20, "c.v[0] = a64_v(a64_d(c.v[1]));");                                                     // fcsel d0, d1, d2, nv: always the first
}
TEST_CASE(moves) {
    is(0x1E204020, "c.v[0] = a64_v(a64_s(c.v[1]));");
    is(0x1E2E1000, "c.v[0] = a64_v(1.0f);");
    is(0x1E7A1000, "c.v[0] = a64_v(-0.25);");
    is(0x1E270020, "c.v[0] = uint32_t(c.x[1]);");                                                         // fmov s0, w1
    is(0x9E670020, "c.v[0] = c.x[1];");
    is(0x1E260020, "c.x[0] = uint32_t(c.v[1]);");
    is(0x9E660020, "c.x[0] = uint64_t(c.v[1]);");
    is(0x9EAE0020, "c.x[0] = uint64_t(c.v[1] >> 64);");                                                   // fmov x0, v1.d[1]
    is(0x9EAF0020, "c.v[0] = a64_pair(uint64_t(c.v[0]), c.x[1]);");                                       // fmov v0.d[1], x1
}
TEST_CASE(refusals) {
    refused(0x1EE22820, "ARMv8.2");                                                                       // fadd h0, h1, h2
    refused(0x1EF80020, "ARMv8.2");                                                                       // fcvtzs w0, h1
    refused(0x1FC20C20, "ARMv8.2");                                                                       // fmadd h0, h1, h2, h3
    refused(0x1EE70020, "ARMv8.2");                                                                       // fmov h0, w1
    refused(0x1EEE1000, "ARMv8.2");                                                                       // fmov h0, #1.0
}

// The 8 bits of fmov as text, read back as a compiler reads it: VFPExpandImm of the manual.
TEST_CASE(numbers) {
    const std::string head = "c.v[0] = a64_v(";
    for (uint32_t value = 0; value < 256; ++value) {
        const bool b = value >> 6 & 1;
        const uint32_t single = (value >> 7) << 31 | (b ? 0x3E000000u : 0x40000000u) | (value & 63) << 19;
        const uint64_t twice = uint64_t(value >> 7) << 63 | (b ? 0x3FC0000000000000u : 0x4000000000000000u) | uint64_t(value & 63) << 48;
        const Emitted s = emitted(0x1E201000 | value << 13), d = emitted(0x1E601000 | value << 13);
        CHECK(s.text.compare(0, head.size(), head) == 0 && d.text.compare(0, head.size(), head) == 0);
        char *s_end, *d_end;
        const float s_read = std::strtof(s.text.c_str() + head.size(), &s_end);
        const double d_read = std::strtod(d.text.c_str() + head.size(), &d_end);
        CHECK_EQ(std::bit_cast<uint32_t>(s_read), single);
        CHECK_EQ(std::bit_cast<uint64_t>(d_read), twice);
        CHECK_STR(s_end, "f);");
        CHECK_STR(d_end, ");");
    }
}

TEST_MAIN_BEGIN
    RUN(arithmetic);
    RUN(conversions);
    RUN(comparisons);
    RUN(moves);
    RUN(refusals);
    RUN(numbers);
TEST_MAIN_END
