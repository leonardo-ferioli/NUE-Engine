// The PSP's coprocessor 1 through the whole path: assembled (make_fpu_allegrex.cpp), translated, compiled, run. Every instruction, in the four modes that the guest itself sets, with FS and without, against floating
// point worked out with whole numbers (fpu_reference.hpp) and the rules at the head of ops/fpu.hpp. hrydgard/pspautotests (tests/cpu/fpu, commit 59f23c04) recorded those rules on a console; it has no licence, so
// the operands and the results here are this test's own.
#include "fpu_allegrex.h"

#include "fpu_instructions.hpp"
#include "fpu_reference.hpp"
#include "mips/pipeline_machine.hpp"
#include "nue_test.h"

#include <iterator>

using namespace nue::legacy::mips::test;
namespace fpu = nue::legacy::mips::ops::fpu;
namespace reference = fpu_reference;
using fpu_guest::Kind;

struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi32; };
using Machine = PipelineMachine<PspEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_fpu_allegrex "/fpu_allegrex.nmp";
static constexpr uint32_t kBlock = Machine::kData;

struct Outcome { uint32_t bits, fcr31; };
static Outcome run(Machine& m, uint32_t function, uint32_t a, uint32_t b, uint32_t fcr31) {
    m.write<uint32_t>(kBlock, a);
    m.write<uint32_t>(kBlock + 4, b);
    m.write<uint32_t>(kBlock + 8, 0x0BADF00D);
    m.write<uint32_t>(kBlock + 12, fcr31);
    m.write<uint32_t>(kBlock + 16, 0xFFFFFFFF);
    m.call_at(function, kBlock);
    return {m.read<uint32_t>(kBlock + 8), m.read<uint32_t>(kBlock + 16)};
}
static uint32_t exceptions(uint32_t fcr31) { return (fcr31 >> 12 & 31) == (fcr31 >> 2 & 31) ? fcr31 >> 12 & 31 : 0xFF; }

static reference::Result expected_of(const fpu_guest::Instruction& i, uint32_t a, uint32_t b, uint32_t fcr31) {
    switch (i.kind) {
    case Kind::arithmetic: return reference::calculate(reference::kSingle, reference::Console::psp, i.symbol, a, b, fcr31);
    case Kind::one: return {i.symbol == 'a' ? a & 0x7FFFFFFF : a ^ 0x80000000, 0};                 // of a NaN too
    case Kind::whole: return reference::to_whole(reference::kSingle, a, 32, i.mode == 4 ? fcr31 & 3 : i.mode);
    case Kind::from_whole: return reference::from_whole(reference::kSingle, int32_t(a), fcr31);
    case Kind::compare: return reference::compare(reference::kSingle, i.mode, a, b);
    default: return {a, 0};
    }
}

TEST_CASE(every_instruction) {
    Machine m(kGuest, fpu32_module);
    reference::Tally tally;
    reference::Random random;
    for (const fpu_guest::Instruction& i : fpu_guest::instructions(false)) {
        const uint32_t function = m[i.name.c_str()];
        const auto look = [&](uint32_t a, uint32_t b, uint32_t fcr31) {
            const uint32_t before = i.kind == Kind::compare && ((a ^ b) & 1) ? fcr31 | kFcr31Condition : fcr31;
            const Outcome got = run(m, function, a, b, before);
            const reference::Result expected = expected_of(i, a, b, before);
            const bool compares = i.kind == Kind::compare;
            tally.see(i.name.c_str(), a, b, before, compares ? got.fcr31 >> 23 & 1 : got.bits, expected.bits, exceptions(got.fcr31), expected.exceptions);
            if (compares) CHECK_EQ(got.bits, 0x0BADF00Du);
            CHECK_EQ(got.fcr31 & 0x01000F83, before & 0x01000F83);
        };
        for (uint32_t mode = 0; mode < 4; ++mode) {
            const uint32_t fcr31 = mode | (mode & 1 ? kFcr31Flush : 0u) | 0xE00;                    // the enable bits that a thread of the console starts with
            for (unsigned k = 0; k < 120; ++k) {
                uint64_t a, b;
                random.pair(reference::kSingle, &a, &b);
                look(uint32_t(a), uint32_t(b), fcr31);
                look(uint32_t(a), uint32_t(b), fcr31 ^ kFcr31Flush);
            }
            for (const uint32_t a : reference::kSingles) look(a, reference::kSingles[(a >> 20) % std::size(reference::kSingles)], fcr31);
        }
    }
    CHECK(tally.looked > 35000);
    CHECK_EQ(tally.wrong, 0u);
}

// The rules one by one, with results worked out by hand.
TEST_CASE(rules_of_the_console) {
    Machine m(kGuest, fpu32_module);
    constexpr uint32_t fs = kFcr31Flush, inf = 0x7F800000, own_nan = 0x7FC00000;
    const struct { const char* function; uint32_t fcr31, a, b, result; } rows[] = {
        // A NaN made by the operation is the positive one; the first one among the operands is passed on, quiet, with its sign and the rest of its bits
        {"s_div", 0, 0, 0, own_nan},
        {"s_mul", 0, inf, 0x80000000, own_nan},
        {"s_sub", 0, inf, inf, own_nan},
        {"s_sqrt", 0, 0xC0800000, 0, own_nan},
        {"s_sqrt", 0, 0x80000000, 0, 0x80000000},
        {"s_add", 0, 0x7F800123, 0xFFC00001, 0x7FC00123},
        {"s_sub", 0, 0x40000000, 0xFFC00077, 0xFFC00077},
        {"s_abs", 0, 0xFF800123, 0, 0x7F800123},
        // FS: half the smallest normal number is a small one, or zero with its sign in every mode; a small number and zero make the small number; operands are never cleared
        {"s_mul", 0, 0x00800000, 0x3F000000, 0x00400000},
        {"s_mul", fs, 0x00800000, 0x3F000000, 0},
        {"s_mul", fs | 2, 0x00800000, 0x3F000000, 0},
        {"s_mul", fs | 3, 0x80800000, 0x3F000000, 0x80000000},
        {"s_mul", 0, 0x00FFFFFF, 0x3F000000, 0x00800000},
        {"s_mul", fs, 0x00FFFFFF, 0x3F000000, 0},
        {"s_add", fs, 0x00300000, 0, 0x00300000},
        {"s_sub", fs, 0, 0x00300000, 0x80300000},
        {"s_sub", fs, 0x00900000, 0x00800000, 0},
        {"s_add", fs, 0x00400000, 0x00400000, 0x00800000},
        {"s_add", fs | 2, 0x3F800000, 0x00000001, 0x3F800001},
        {"s_mul", fs, 0x00400000, 0x4B000000, 0x0B800000},
        {"s_ceil_w", fs, 0x00000001, 0, 1},
        {"s_floor_w", fs, 0x80000001, 0, 0xFFFFFFFF},
        // Out of range: the nearest end. A NaN: the upper end, whatever its sign
        {"s_trunc_w", 0, 0x4F000000, 0, 0x7FFFFFFF},
        {"s_trunc_w", 0, 0xCF000001, 0, 0x80000000},
        {"s_cvt_w", 0, 0xFFC00000, 0, 0x7FFFFFFF},
        {"s_floor_w", 0, 0xFF800000, 0, 0x80000000},
        // round.w.s: from the middle to the even number, in every mode. cvt.w.s: as fcr31 says
        {"s_round_w", 0, 0x40200000, 0, 2},
        {"s_round_w", 2, 0x40200000, 0, 2},
        {"s_round_w", 1, 0x40600000, 0, 4},
        {"s_cvt_w", 2, 0x40200000, 0, 3},
        {"s_cvt_w", 3, 0xC0200000, 0, 0xFFFFFFFD},
        {"w_cvt_s", 0, 16777219, 0, 0x4B800002},
        {"w_cvt_s", 1, 16777219, 0, 0x4B800001},
    };
    for (const auto& r : rows) {
        const uint32_t got = run(m, m[r.function], r.a, r.b, r.fcr31).bits;
        if (got != r.result) std::printf("  %s(%08x, %08x), fcr31 %x: %08x instead of %08x\n", r.function, unsigned(r.a), unsigned(r.b), unsigned(r.fcr31), unsigned(got), unsigned(r.result));
        CHECK_EQ(got, r.result);
    }
}

TEST_CASE(branches) {
    Machine m(kGuest, fpu32_module);
    const struct { const char* late; const char* early; bool when, likely; } kinds[] = {
        {"branch_f", "early_branch_f", false, false}, {"branch_t", "early_branch_t", true, false}, {"branch_fl", "early_branch_fl", false, true}, {"branch_tl", "early_branch_tl", true, true}};
    for (const auto& k : kinds) for (const bool before : {false, true}) for (const float b : {1.0f, 2.0f}) {
        const float a = 1.0f;
        const auto value = [&](bool condition) { const bool taken = condition == k.when; return (taken ? 1u : 0u) + (taken || !k.likely ? 100u : 0u) + (a == b ? 1000u : 0u); };
        CHECK_EQ(m.call(k.late, a, b, uint32_t(before)), value(a == b));
        CHECK_EQ(m.call(k.early, a, b, uint32_t(before)), value(before));                            // right behind the comparison: the condition from before it. cfc1 finds the new one
    }
    for (const uint32_t skip : {0u, 1u}) {
        CHECK_EQ(m.call("into_branch", 1.0f, 2.0f, skip), 1u);                                      // less, not equal
        CHECK_EQ(m.call("into_branch", 1.0f, 1.0f, skip), 0u);                                      // equal, not less
    }
    CHECK_EQ(m.call("slot_compare", 1.0f, 1.0f), 0u);
    CHECK_EQ(m.call("branch_t", 1.0f, 1.0f, 0u), 1101u);
}

TEST_CASE(modes_in_one_function) {
    Machine m(kGuest, fpu32_module);
    m.call("all_modes", kBlock);
    const uint32_t expected[4][6] = {                                                              // 1 + 2^-30, -1 - 2^-30, 2.5, the root of 2 and 2^24 + 1, by hand
        {0x3F800000, 0xBF800000, 2, 0x3FB504F3, 0x4B800000, 0},
        {0x3F800000, 0xBF800000, 2, 0x3FB504F3, 0x4B800000, 1},
        {0x3F800001, 0xBF800000, 3, 0x3FB504F4, 0x4B800001, 2},
        {0x3F800000, 0xBF800001, 2, 0x3FB504F3, 0x4B800000, 3}};
    for (unsigned mode = 0; mode < 4; ++mode) for (unsigned k = 0; k < 6; ++k) CHECK_EQ(m.read<uint32_t>(kBlock + 24 * mode + 4 * k), expected[mode][k]);
}

TEST_CASE(control_registers_and_calls) {
    Machine m(kGuest, fpu32_module);
    m.call("control_registers", kBlock);
    CHECK_EQ(m.read<uint32_t>(kBlock), 0x3351u);
    CHECK_EQ(m.read<uint32_t>(kBlock + 4), 0x3351u);
    CHECK_EQ(m.read<uint32_t>(kBlock + 8), 0u);
    CHECK_EQ(m.read<uint32_t>(kBlock + 12), 0x0181F07Fu);
    m.write<float>(kBlock, 2.0f);
    m.write<float>(kBlock + 4, -3.0f);
    m.write<float>(kBlock + 8, 6.0f);
    CHECK(m.call<float>("length", kBlock) == 7.0f);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(rules_of_the_console);
RUN(branches);
RUN(modes_in_one_function);
RUN(control_registers_and_calls);
TEST_MAIN_END
