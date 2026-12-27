// The arithmetic of the ARMv6 (nue_legacy/arm/a32/media.h), called by hand as the recompiler writes the calls: each function over some 3,700 inputs against the second model of
// a32/media/model.hpp, and both against known answers.
#include "a32/media/model.hpp"
#include "nue_legacy/arm/a32/media.h"
#include "nue_test.h"

using namespace media_test;
using namespace nue::legacy::arm;

namespace {

struct Call { const char* text; void (*run)(State&); };
uint64_t pair(const State& s) { return uint64_t(s.r[1]) << 32 | s.r[0]; }
void keep(State& s, uint64_t v) { s.r[0] = uint32_t(v); s.r[1] = uint32_t(v >> 32); }

#define RUNS [](State& s)
#define GE(name) {#name " r0, r1, r2", RUNS { s.r[0] = a32_##name(s.r[1], s.r[2], s.ge); }},
#define NO_GE(name) {#name " r0, r1, r2", RUNS { s.r[0] = a32_##name(s.r[1], s.r[2]); }},
#define SIX(each, prefix) each(prefix##add16) each(prefix##asx) each(prefix##sax) each(prefix##sub16) each(prefix##add8) each(prefix##sub8)
const Call kFunctions[] = {
    SIX(GE, s) SIX(GE, u) SIX(NO_GE, q) SIX(NO_GE, sh) SIX(NO_GE, uq) SIX(NO_GE, uh)
    {"sel r0, r1, r2", RUNS { s.r[0] = a32_sel(s.r[1], s.r[2], s.ge); }},
    {"sxtb r0, r2", RUNS { s.r[0] = a32_sxtb(s.r[2]); }},
    {"sxtb r0, r2, ror #24", RUNS { s.r[0] = a32_sxtb(a32_ror(s.r[2], 24)); }},
    {"sxth r0, r2, ror #8", RUNS { s.r[0] = a32_sxth(a32_ror(s.r[2], 8)); }},
    {"uxtb r0, r2, ror #16", RUNS { s.r[0] = a32_uxtb(a32_ror(s.r[2], 16)); }},
    {"uxth r0, r2, ror #24", RUNS { s.r[0] = a32_uxth(a32_ror(s.r[2], 24)); }},
    {"sxtb16 r0, r2", RUNS { s.r[0] = a32_sxtb16(s.r[2]); }},
    {"uxtb16 r0, r2, ror #8", RUNS { s.r[0] = a32_uxtb16(a32_ror(s.r[2], 8)); }},
    {"sxtab r0, r1, r2", RUNS { s.r[0] = s.r[1] + a32_sxtb(s.r[2]); }},
    {"sxtab16 r0, r1, r2, ror #8", RUNS { s.r[0] = a32_add_halves(s.r[1], a32_sxtb16(a32_ror(s.r[2], 8))); }},
    {"uxtab16 r0, r1, r2", RUNS { s.r[0] = a32_add_halves(s.r[1], a32_uxtb16(s.r[2])); }},
    {"rev r0, r2", RUNS { s.r[0] = a32_rev(s.r[2]); }},
    {"rev16 r0, r2", RUNS { s.r[0] = a32_rev16(s.r[2]); }},
    {"revsh r0, r2", RUNS { s.r[0] = a32_revsh(s.r[2]); }},
    {"pkhbt r0, r1, r2, lsl #16", RUNS { s.r[0] = a32_pkhbt(s.r[1], s.r[2] << 16); }},
    {"pkhtb r0, r1, r2, asr #16", RUNS { s.r[0] = a32_pkhtb(s.r[1], a32_asr(s.r[2], 16)); }},
    {"ssat r0, #1, r1", RUNS { s.r[0] = a32_ssat(s.r[1], 1, s.q); }},
    {"ssat r0, #8, r1, lsl #4", RUNS { s.r[0] = a32_ssat(s.r[1] << 4, 8, s.q); }},
    {"ssat r0, #16, r1", RUNS { s.r[0] = a32_ssat(s.r[1], 16, s.q); }},
    {"ssat r0, #32, r1", RUNS { s.r[0] = a32_ssat(s.r[1], 32, s.q); }},
    {"usat r0, #0, r1", RUNS { s.r[0] = a32_usat(s.r[1], 0, s.q); }},
    {"usat r0, #8, r1, asr #16", RUNS { s.r[0] = a32_usat(a32_asr(s.r[1], 16), 8, s.q); }},
    {"usat r0, #31, r1", RUNS { s.r[0] = a32_usat(s.r[1], 31, s.q); }},
    {"ssat16 r0, #1, r1", RUNS { s.r[0] = a32_ssat16(s.r[1], 1, s.q); }},
    {"ssat16 r0, #12, r1", RUNS { s.r[0] = a32_ssat16(s.r[1], 12, s.q); }},
    {"ssat16 r0, #16, r1", RUNS { s.r[0] = a32_ssat16(s.r[1], 16, s.q); }},
    {"usat16 r0, #0, r1", RUNS { s.r[0] = a32_usat16(s.r[1], 0, s.q); }},
    {"usat16 r0, #8, r1", RUNS { s.r[0] = a32_usat16(s.r[1], 8, s.q); }},
    {"usat16 r0, #15, r1", RUNS { s.r[0] = a32_usat16(s.r[1], 15, s.q); }},
    {"usad8 r0, r1, r2", RUNS { s.r[0] = a32_usad8(s.r[1], s.r[2]); }},
    {"usada8 r0, r1, r2, r3", RUNS { s.r[0] = s.r[3] + a32_usad8(s.r[1], s.r[2]); }},
    {"smuad r0, r1, r2", RUNS { s.r[0] = a32_smuad(s.r[1], s.r[2], s.q); }},
    {"smuadx r0, r1, r2", RUNS { s.r[0] = a32_smuad(s.r[1], a32_ror(s.r[2], 16), s.q); }},
    {"smusd r0, r1, r2", RUNS { s.r[0] = a32_smusd(s.r[1], s.r[2]); }},
    {"smusdx r0, r1, r2", RUNS { s.r[0] = a32_smusd(s.r[1], a32_ror(s.r[2], 16)); }},
    {"smlad r0, r1, r2, r3", RUNS { s.r[0] = a32_smlad(s.r[1], s.r[2], s.r[3], s.q); }},
    {"smlsd r0, r1, r2, r3", RUNS { s.r[0] = a32_smlsd(s.r[1], s.r[2], s.r[3], s.q); }},
    {"smlald r0, r1, r2, r3", RUNS { keep(s, a32_smlald(s.r[2], s.r[3], pair(s))); }},
    {"smlsld r0, r1, r2, r3", RUNS { keep(s, a32_smlsld(s.r[2], s.r[3], pair(s))); }},
    {"smmul r0, r1, r2", RUNS { s.r[0] = a32_smmul(s.r[1], s.r[2], 0); }},
    {"smmulr r0, r1, r2", RUNS { s.r[0] = a32_smmul(s.r[1], s.r[2], 0x80000000); }},
    {"smmla r0, r1, r2, r3", RUNS { s.r[0] = a32_smmla(s.r[1], s.r[2], s.r[3], 0); }},
    {"smmlar r0, r1, r2, r3", RUNS { s.r[0] = a32_smmla(s.r[1], s.r[2], s.r[3], 0x80000000); }},
    {"smmls r0, r1, r2, r3", RUNS { s.r[0] = a32_smmls(s.r[1], s.r[2], s.r[3], 0); }},
    {"smmlsr r0, r1, r2, r3", RUNS { s.r[0] = a32_smmls(s.r[1], s.r[2], s.r[3], 0x80000000); }},
    {"umaal r0, r1, r2, r3", RUNS { keep(s, a32_umaal(s.r[2], s.r[3], s.r[0], s.r[1])); }},
};

// Answers that come from neither side.
struct Known { const char* text; State in, out; };
const Known kKnown[] = {
    // Dynarmic's own cases, tests/A32/test_arm_instructions.cpp and test_thumb_instructions.cpp at a466015 (0BSD, Copyright (c) 2016 MerryMage; the licence is in
    // src/legacy/arm/third_party/dynarmic), each once a mistake of a recompiler: a half of 0x8000 that is subtracted, a half of 0 that is, and two products of the greatest size
    {"shsax r0, r1, r2", {{0, 0x2F7FB1D4, 0x17498000, 0}, 0, 0}, {{0x57BFE48E, 0x2F7FB1D4, 0x17498000, 0}, 0, 0}},
    {"uasx r0, r1, r2", {{0, 0x8ED38F4C, 0x0000261D, 0}, 0, 0}, {{0xB4F08F4C, 0x8ED38F4C, 0x0000261D, 0}, 0, 3}},
    {"smuad r0, r1, r2", {{0, 0x80008000, 0x80008000, 0}, 0, 0}, {{0x80000000, 0x80008000, 0x80008000, 0}, 1, 0}},
    {"revsh r0, r2", {{0, 0, 0x12345678, 0}, 0, 0}, {{0x00007856, 0, 0x12345678, 0}, 0, 0}},
    // worked out by hand from ARM's manual
    {"sadd8 r0, r1, r2", {{0, 0x7F80FF01, 0x0180FF02, 0}, 0, 0}, {{0x8000FE03, 0x7F80FF01, 0x0180FF02, 0}, 0, 9}},            // 128, -256, -2, 3
    {"uadd8 r0, r1, r2", {{0, 0xFF80017F, 0x01800180, 0}, 0, 0}, {{0x000002FF, 0xFF80017F, 0x01800180, 0}, 0, 0xC}},
    {"usub8 r0, r1, r2", {{0, 0x00018005, 0x01017F05, 0}, 0, 0}, {{0xFF000100, 0x00018005, 0x01017F05, 0}, 0, 7}},
    {"ssub16 r0, r1, r2", {{0, 0x80007FFF, 0x00018000, 0}, 0, 0}, {{0x7FFFFFFF, 0x80007FFF, 0x00018000, 0}, 0, 3}},           // -32769, 65535
    {"qsub16 r0, r1, r2", {{0, 0x80007FFF, 0x00018000, 0}, 0, 5}, {{0x80007FFF, 0x80007FFF, 0x00018000, 0}, 0, 5}},
    {"uqsub8 r0, r1, r2", {{0, 0x00FF1020, 0x01012010, 0}, 0, 5}, {{0x00FE0010, 0x00FF1020, 0x01012010, 0}, 0, 5}},
    {"uhsub8 r0, r1, r2", {{0, 0x00FF0302, 0x01000101, 0}, 0, 0}, {{0xFF7F0100, 0x00FF0302, 0x01000101, 0}, 0, 0}},
    {"sel r0, r1, r2", {{0, 0x11223344, 0xAABBCCDD, 0}, 0, 5}, {{0xAA22CC44, 0x11223344, 0xAABBCCDD, 0}, 0, 5}},
    {"ssat r0, #8, r1, lsl #4", {{0, 0x08000008, 0, 0}, 0, 0}, {{0xFFFFFF80, 0x08000008, 0, 0}, 1, 0}},                       // the shift has made a negative number of it
    {"usat16 r0, #8, r1", {{0, 0xFFFF0100, 0, 0}, 0, 0}, {{0x000000FF, 0xFFFF0100, 0, 0}, 1, 0}},
    {"usad8 r0, r1, r2", {{0, 0x00FF0510, 0xFF00100A, 0}, 0, 0}, {{255 + 255 + 11 + 6, 0x00FF0510, 0xFF00100A, 0}, 0, 0}},
    {"smlsd r0, r1, r2, r3", {{0, 0x00017FFF, 0xFFFF7FFF, 0x7FFFFFFF}, 0, 0}, {{0xBFFF0001, 0x00017FFF, 0xFFFF7FFF, 0x7FFFFFFF}, 1, 0}},
    {"smmulr r0, r1, r2", {{0, 0x00010000, 0x00008000, 0}, 0, 0}, {{1, 0x00010000, 0x00008000, 0}, 0, 0}},                    // one half, rounded up
    {"smmls r0, r1, r2, r3", {{0, 1, 1, 1}, 0, 0}, {{0, 1, 1, 1}, 0, 0}},                                                     // 2^32 - 1 has nothing above
    {"smlald r0, r1, r2, r3", {{0xFFFFFFFF, 0, 1, 1}, 0, 0}, {{0, 1, 1, 1}, 0, 0}},
    {"umaal r0, r1, r2, r3", {{0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF}, 0, 0}, {{0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF}, 0, 0}},
};

}  // namespace

TEST_CASE(every_function_against_the_model) {
    for (const Call& f : kFunctions) {
        CHECK(Line(f.text).arithmetic());
        CHECK_EQ(wrong(f.text, f.run), 0);
    }
}
TEST_CASE(known_answers) {
    for (const Known& k : kKnown) {
        State model = k.in, function = k.in;
        Line(k.text).run(model);
        const Call* found = nullptr;
        for (const Call& f : kFunctions) if (!std::strcmp(f.text, k.text)) found = &f;
        CHECK(found != nullptr);
        if (found) found->run(function);
        if (!(model == k.out) || !(function == k.out)) std::printf("  %s: %08x %08x q %u ge %x, the model %08x %08x q %u ge %x\n", k.text, function.r[0], function.r[1], function.q, function.ge,
                                                                 model.r[0], model.r[1], model.q, model.ge);
        CHECK(model == k.out);
        CHECK(function == k.out);
    }
}
// The model itself: a condition that does not hold, and a register that is operand and result.
TEST_CASE(the_model_reads_text) {
    State s{{5, 0x01010101, 0x02020202, 0}, 0, 0, true};
    Line("uadd8ne r0, r1, r2").run(s);
    CHECK_EQ(s.r[0], 5u);
    s.z = false;
    Line("uadd8ne r0, r1, r2").run(s);
    CHECK_EQ(s.r[0], 0x03030303u);
    Line("seleq r0, r1, r2").run(s);
    CHECK_EQ(s.r[0], 0x03030303u);
    Line("uadd8 r0, r0, r0").run(s);
    CHECK_EQ(s.r[0], 0x06060606u);
    for (const char* other : {"ldrex r0, [r1]", "cpsie i", "cps #0x13", "clrex", "setend le", "srsdb sp!, #0x13", "wfe", "mul r0, r1, r2"}) CHECK(!Line(other).arithmetic());
}
// A constant stays one: the compiler works these out while it translates.
static_assert(a32_shsax(0x2F7FB1D4, 0x17498000) == 0x57BFE48E && a32_rev(0x11223344) == 0x44332211 && a32_usad8(0x01020304, 0x04030201) == 8);

TEST_MAIN_BEGIN
RUN(every_function_against_the_model);
RUN(known_answers);
RUN(the_model_reads_text);
TEST_MAIN_END
