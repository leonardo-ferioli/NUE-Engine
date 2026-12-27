// The text that the tool writes for coprocessor 1: nothing that the decoder takes for an instruction of it is left without a translation, an even register number never asks for FR, and a comparison and its branch
// agree on where the condition is. What the text does is the business of test_fpu_vr4300 and test_fpu_allegrex.
#include "emit/groups.hpp"

#include "nue_test.h"

#include <initializer_list>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::recomp;

static constexpr uint32_t kAddress = 0x00010000;

// A function of these words, and the text of the one at `index`; for a branch its condition. "" when nobody knows it.
static std::string text_of(Profile profile, std::initializer_list<uint32_t> words, unsigned index = 0) {
    Program p;
    p.profile = profile;
    p.sections.resize(1);
    p.sections[0].address = kAddress;
    p.sections[0].size = uint32_t(4 * words.size());
    for (const uint32_t w : words) for (unsigned k = 0; k < 4; ++k) p.sections[0].bytes.push_back(uint8_t(w >> (big_endian(profile) ? 24 - 8 * k : 8 * k)));
    Analysis a;
    a.functions.resize(1);
    a.functions[0].address = kAddress;
    a.functions[0].size = p.sections[0].size;
    const Config config{};
    Problems problems;
    std::string out;
    Unit unit(p, config, a, 0, out, problems);
    const Instruction i = decode(profile, kAddress + 4 * index, words.begin()[index]);
    if (!i.valid) return "";
    if (i.branch()) {
        std::string condition;
        return condition_fpu(unit, i, &condition) ? condition : "";
    }
    return emit_fpu_vr4300(unit, i) || emit_fpu_allegrex(unit, i) ? out.empty() ? "nothing" : out : "";
}
static constexpr uint32_t cop1(unsigned format, unsigned ft, unsigned fs, unsigned fd, unsigned function) { return 0x11u << 26 | format << 21 | ft << 16 | fs << 11 | fd << 6 | function; }

static void same(const std::string& text, const char* expected) { CHECK_STR(text.c_str(), expected); }

// Every value of the fields that choose an instruction, with registers that have to be zero and others.
TEST_CASE(nothing_is_left) {
    for (const Profile profile : {Profile::vr4300, Profile::allegrex}) {
        unsigned known = 0;
        const auto look = [&](uint32_t word) {
            const Instruction i = decode(profile, kAddress, word);
            if (!i.valid) return;
            ++known;
            // The decoder takes the tables of the VR4300 where the PSP's have nothing, and lets the 64-bit moves pass. The PSP has none: the tool refuses them
            const bool refused = profile == Profile::allegrex && (i.rs() == 0x01 || i.rs() == 0x05) && i.op() == 0x11;
            if (text_of(profile, {word, 0}).empty() == refused) return;
            std::printf("  %s: %s for %s\n", profile_name(profile), refused ? "a translation" : "no translation", i.text().c_str());
            CHECK(false);
        };
        for (unsigned format = 0; format < 32; ++format) for (unsigned ft = 0; ft < 4; ++ft) for (unsigned function = 0; function < 64; ++function) {
            look(cop1(format, ft, 2, 4, function));
            look(cop1(format, ft, 2, 0, function));
        }
        for (const unsigned op : {0x31u, 0x35u, 0x39u, 0x3Du}) if (profile == Profile::vr4300 || !(op & 4)) look(op << 26 | 4u << 21 | 6u << 16 | 8);      // the PSP has its vector unit at 0x35 and 0x3D
        // Enough words were instructions: the decoder was asked the right questions
        CHECK(known > (profile == Profile::vr4300 ? 200u : 80u));
    }
}

TEST_CASE(who_asks_for_fr) {
    const auto asks = [](uint32_t word) { return text_of(Profile::vr4300, {word}).find("ops::fpu::paired") != std::string::npos || text_of(Profile::vr4300, {word}).find("word(ctx") != std::string::npos; };
    for (const unsigned format : {0x10u, 0x11u}) for (const unsigned function : {0x00u, 0x02u, 0x3Cu}) {
        const unsigned fd = function < 0x30 ? 5 : 0;
        CHECK(!asks(cop1(format, 6, 2, fd, function)));                                             // an odd destination and an odd second operand are what they say
        CHECK(!asks(cop1(format, 7, 2, fd, function)));
        CHECK(asks(cop1(format, 6, 3, fd, function)));
    }
    for (const unsigned move : {0x00u, 0x01u, 0x04u, 0x05u}) {
        CHECK(!asks(cop1(move, 8, 12, 0, 0)));
        CHECK(asks(cop1(move, 8, 13, 0, 0)));
    }
    for (const unsigned op : {0x31u, 0x35u, 0x39u, 0x3Du}) {
        CHECK(!asks(op << 26 | 29u << 21 | 20u << 16 | 16));
        CHECK(asks(op << 26 | 29u << 21 | 21u << 16 | 16));
    }
    same(text_of(Profile::vr4300, {cop1(0x10, 6, 2, 4, 0)}), "    ops::fpu::put(ctx.f[4], ops::fpu::add(ctx, ctx.f[2].f32, ctx.f[6].f32));\n");
    same(text_of(Profile::vr4300, {0x31u << 26 | 29u << 21 | 20u << 16 | 16}), "    ctx.f[20].u32 = MIPS_RAM_LOAD_U32(lo32(ctx.r[29]) + 0x10u);\n");
    same(text_of(Profile::allegrex, {cop1(0x10, 0, 3, 4, 0x0D)}), "    ops::fpu::put(ctx.f[4], ops::fpu::truncate<int32_t>(ctx, ctx.f[3].f32));\n");
}

TEST_CASE(a_comparison_and_its_branch) {
    constexpr uint32_t compare = cop1(0x10, 4, 2, 0, 0x32), branch = 0x11u << 26 | 8u << 21 | 1u << 16 | 2, unless = 0x11u << 26 | 8u << 21 | 2, nop = 0;
    constexpr uint32_t beq = 0x04u << 26 | 4u << 21 | 5u << 16 | 4, beql = 0x14u << 26 | 4u << 21 | 5u << 16 | 4, b = 0x04u << 26 | 4, jr = 0x03E00008;
    // Whether each of the two, at `at` and right behind it, was written for a branch that comes too early. They must say the same.
    const auto early = [&](Profile profile, std::initializer_list<uint32_t> words, unsigned at) {
        const bool first = text_of(profile, words, at).find("compare_before_branch") != std::string::npos, second = text_of(profile, words, at + 1).find("condition_behind_compare") != std::string::npos;
        CHECK_EQ(first, second);
        return first;
    };
    CHECK(early(Profile::allegrex, {compare, branch, nop}, 0));
    CHECK(early(Profile::allegrex, {nop, compare, unless, nop}, 1));
    CHECK(early(Profile::allegrex, {beq, compare, branch, nop}, 1));                                // when beq is not taken
    CHECK(!early(Profile::allegrex, {beql, compare, branch, nop}, 1));                              // then this slot does not run
    CHECK(!early(Profile::allegrex, {b, compare, branch, nop}, 1));
    CHECK(!early(Profile::allegrex, {jr, compare, branch, nop}, 1));
    CHECK(!early(Profile::vr4300, {compare, branch, nop}, 0));
    same(text_of(Profile::allegrex, {compare, nop, branch, nop}, 2), "(ctx.fcr31 & 0x800000u) != 0");
    same(text_of(Profile::r5900, {nop, unless, nop}, 1), "(ctx.fcr31 & 0x800000u) == 0");
    same(text_of(Profile::allegrex, {compare, unless, nop}, 1), "!ops::fpu::condition_behind_compare(ctx)");
}

TEST_MAIN_BEGIN
RUN(nothing_is_left);
RUN(who_asks_for_fr);
RUN(a_comparison_and_its_branch);
TEST_MAIN_END
