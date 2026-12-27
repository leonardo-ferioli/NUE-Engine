// The Nintendo 64's coprocessor 1 through the whole path: assembled (make_fpu_vr4300.cpp), translated, compiled, run.
//   - every instruction, in the four modes that the guest itself sets, with FS and without: against floating point worked out with whole numbers (fpu_reference.hpp);
//   - rows that the console recorded: n64-systemtest, src/tests/cop1/mod.rs (MIT, (c) 2021 lemmy-64, commit 196f5421: licence in src/legacy/mips/licenses/lemmy-64__n64-systemtest.txt), and the check values of
//     PeterLemon/N64, CPUTest/CP1 (Unlicense, commit 7085543e);
//   - which bits an odd register is with FR = 0 and FR = 1: full_vs_half_mode.rs of the first, registers and expected values.
#include "fpu_vr4300.h"

#include "fpu_instructions.hpp"
#include "fpu_reference.hpp"
#include "mips/pipeline_machine.hpp"
#include "nue_test.h"

#include <iterator>
#include <limits>
#include <utility>

using namespace nue::legacy::mips::test;
namespace fpu = nue::legacy::mips::ops::fpu;
namespace reference = fpu_reference;
using fpu_guest::Kind;

struct N64Env { using Context = Vr4300Context; using Memory = FlatBigEndianMemory; static constexpr Abi abi = Abi::o32; };
using Machine = PipelineMachine<N64Env>;
static constexpr const char* kGuest = NUE_GUEST_DIR_fpu_vr4300 "/fpu_vr4300.nmp";
static constexpr uint32_t kBlock = Machine::kData;

struct Outcome { uint64_t bits; uint32_t fcr31; };
static Outcome run(Machine& m, uint32_t function, uint64_t a, uint64_t b, uint32_t fcr31) {
    m.write<uint64_t>(kBlock, a);
    m.write<uint64_t>(kBlock + 8, b);
    m.write<uint64_t>(kBlock + 16, 0xDECAFBAD0BADF00Dull);
    m.write<uint32_t>(kBlock + 24, fcr31);
    m.write<uint32_t>(kBlock + 28, 0xFFFFFFFF);
    m.call_at(function, kBlock);
    return {m.read<uint64_t>(kBlock + 16), m.read<uint32_t>(kBlock + 28)};
}
static uint32_t exceptions(uint32_t fcr31) { return (fcr31 >> 12 & 31) == (fcr31 >> 2 & 31) ? fcr31 >> 12 & 31 : 0xFF; }

static reference::Result expected_of(const fpu_guest::Instruction& i, uint64_t a, uint64_t b, uint32_t fcr31) {
    const reference::Shape& s = i.format == 0x10 ? reference::kSingle : reference::kDouble;
    const uint64_t sign = uint64_t(1) << s.sign;
    const unsigned mode = i.mode == 4 ? fcr31 & 3 : i.mode;
    if (i.format == 0x10) { a = uint32_t(a); b = uint32_t(b); }
    switch (i.kind) {
    case Kind::arithmetic: return reference::calculate(s, reference::Console::nintendo64, i.symbol, a, b, fcr31);
    case Kind::one: return reference::nan(s, a) ? reference::made_nan(s, reference::Console::nintendo64, a, a) : reference::Result{i.symbol == 'a' ? a & ~sign : a ^ sign, 0};
    case Kind::whole: return reference::to_whole(s, a, i.width, mode);
    case Kind::narrow: return reference::narrow(a, fcr31);
    case Kind::widen: return reference::widen(a);
    case Kind::from_whole: return reference::from_whole(i.mode ? reference::kDouble : reference::kSingle, i.width == 32 ? int64_t(int32_t(uint32_t(a))) : int64_t(a), fcr31);
    case Kind::compare: return reference::compare(s, i.mode, a, b);
    case Kind::move: break;
    }
    return {a, 0};
}

TEST_CASE(every_instruction) {
    Machine m(kGuest, fpu64_module);
    reference::Tally tally;
    reference::Random random;
    for (const fpu_guest::Instruction& i : fpu_guest::instructions(true)) {
        const uint32_t function = m[i.name.c_str()];
        const auto look = [&](uint64_t a, uint64_t b, uint32_t fcr31) {
            const uint32_t before = i.kind == Kind::compare ? (a ^ b) & 1 ? fcr31 : fcr31 | kFcr31Condition : fcr31;       // whatever the condition was
            const Outcome got = run(m, function, a, b, before);
            const reference::Result expected = expected_of(i, a, b, before);
            if (i.kind == Kind::compare) tally.see(i.name.c_str(), a, b, before, got.fcr31 >> 23 & 1, expected.bits, exceptions(got.fcr31), expected.exceptions);
            else if (i.kind == Kind::move) tally.see(i.name.c_str(), a, b, before, got.bits, a, exceptions(got.fcr31), 0);                        // all 64 bits, mov.s too
            else tally.see(i.name.c_str(), a, b, before, got.bits, expected.bits, exceptions(got.fcr31), expected.exceptions);
            if (i.kind == Kind::compare) CHECK(got.bits == 0xDECAFBAD0BADF00Dull);
            CHECK_EQ(got.fcr31 & 0x01000F83, before & 0x01000F83);
        };
        const bool single = i.format == 0x10 || i.format == 0x14;
        const uint64_t upper = single ? 0x1234567800000000ull : 0;                                 // nobody looks at the upper half of a single
        for (uint32_t mode = 0; mode < 4; ++mode) {
            const uint32_t fcr31 = mode | (mode & 1 ? 0u : kFcr31Flush) | 0x800;                   // the enable bit that every program of the console has set
            for (unsigned k = 0; k < 60; ++k) {
                uint64_t a, b;
                random.pair(single ? reference::kSingle : reference::kDouble, &a, &b);
                look(a | upper, b | upper, fcr31);
                look(a | upper, b | upper, fcr31 ^ kFcr31Flush);
            }
            if (single) for (const uint32_t a : reference::kSingles) look(a | upper, reference::kSingles[(a >> 20) % std::size(reference::kSingles)] | upper, fcr31);
            else for (const uint64_t a : reference::kDoubles) look(a, reference::kDoubles[(a >> 50) % std::size(reference::kDoubles)], fcr31);
        }
    }
    CHECK(tally.looked > 50000);
    CHECK_EQ(tally.wrong, 0u);
}

// ---------------------------------------------------------------------------------------------------- rows from the console
static uint64_t of(float v) { return fpu::bits(v); }
static uint64_t of(double v) { return fpu::bits(v); }
static uint64_t of(int32_t v) { return uint32_t(v); }
static uint64_t of(int64_t v) { return uint64_t(v); }
enum Mode : uint32_t { nearest = 0, zero_ = 1, up = 2, down = 3, fs = 1u << 24 };
enum : uint32_t { none = 0, V = 16, Z = 8, OI = 5, UI = 3 };                                       // exceptions; inexact alone is not kept, and not compared

struct Row { const char* function; uint32_t fcr31; uint64_t a, b, result; uint32_t raised; };

TEST_CASE(recorded_by_n64_systemtest) {
    const float smallest = 0x1p-126f, largest = 0x1.FFFFFEp127f, infinite = std::numeric_limits<float>::infinity();
    const uint64_t nan = 0x7FBFFFFF, nan_in = 0x7FC00000, wide_nan = 0x7FF7FFFFFFFFFFFFull, wide_nan_in = 0x7FF8000000000000ull;
    const Row rows[] = {
        {"s_add", nearest, of(-largest), of(largest), 0, none},
        {"s_add", nearest, of(infinite), of(-infinite), nan, V},
        {"s_add", nearest, of(2.0f), nan_in, nan, V},
        {"s_add", nearest, of(1000000000000000.0f), of(0.00000000000000000005f), of(1000000000000000.0f), none},
        {"s_add", up, of(1000000000000000.0f), of(0.00000000000000000005f), of(1000000050000000.0f), none},
        {"s_add", down, of(-1000000000000000.0f), of(-0.00000000000000000005f), of(-1000000050000000.0f), none},
        {"s_add", nearest, of(1000000000000000.0f), of(33600000.0f), of(1000000050000000.0f), none},
        {"s_add", zero_, of(1000000000000000.0f), of(33600000.0f), of(1000000000000000.0f), none},
        {"s_add", nearest, of(3e38f), of(8e37f), of(infinite), OI},
        {"s_add", nearest | fs, of(1.5285104e-37f), of(-1.5391543e-37f), 0x80000000, UI},
        {"s_add", up | fs, of(1.5285104e-37f), of(-1.5391543e-37f), 0x80000000, UI},
        {"s_add", down | fs, of(1.5285104e-37f), of(-1.5391543e-37f), of(-smallest), UI},
        {"s_add", up | fs, of(-1.5285104e-37f), of(1.5391543e-37f), of(smallest), UI},
        {"s_add", down | fs, of(-1.5285104e-37f), of(1.5391543e-37f), 0, UI},
        {"s_div", nearest, of(1.0f), of(10.0f), of(0.1f), none},
        {"s_div", zero_, of(1.0f), of(10.0f), of(0.099999994f), none},
        {"s_div", down, of(1.0f), of(10.0f), of(0.099999994f), none},
        {"s_div", up, of(-1.0f), of(10.0f), of(-0.099999994f), none},
        {"s_div", nearest | fs, of(smallest), of(2.0f), 0, UI},
        {"s_div", up | fs, of(smallest), of(2.0f), of(smallest), UI},
        {"s_div", down | fs, of(-smallest), of(2.0f), of(-smallest), UI},
        {"s_div", nearest | fs, of(smallest), of(1.0000001f), 0, UI},
        {"s_div", up | fs, of(smallest), of(1.0000001f), of(smallest), UI},
        {"s_div", zero_ | fs, of(-smallest), of(1.0000001f), 0x80000000, UI},
        {"s_div", nearest, of(-0.0f), of(0.0f), nan, V},
        {"s_div", nearest, of(2.0f), of(-0.0f), of(-infinite), Z},
        {"s_div", nearest, of(largest), of(0.5f), of(infinite), OI},
        {"s_mul", nearest, of(0.123456789f), of(10.123456789f), of(1.2498095f), none},
        {"s_mul", up, of(0.123456789f), of(10.123456789f), of(1.2498096f), none},
        {"s_mul", down, of(0.123456789f), of(-10.123456789f), of(-1.2498096f), none},
        {"s_mul", nearest, of(infinite), of(-0.0f), nan, V},
        {"s_mul", nearest | fs, of(smallest), of(smallest), 0, UI},
        {"s_mul", up | fs, of(smallest), of(smallest), of(smallest), UI},
        {"s_mul", nearest | fs, of(-smallest), of(0.5f), 0x80000000, UI},
        {"s_sqrt", nearest, of(2.0f), 0, of(1.41421356237309504880f), none},
        {"s_sqrt", nearest, of(-4.0f), 0, nan, V},
        {"s_sqrt", nearest, of(-0.0f), 0, 0x80000000, none},
        {"s_sqrt", nearest, of(largest), 0, of(1.8446743e19f), none},
        {"s_sqrt", up, of(largest), 0, of(1.8446744e19f), none},
        {"s_sqrt", nearest, of(smallest), 0, of(1.0842022e-19f), none},
        {"s_abs", nearest, 0xFFC00000, 0, nan, V},
        {"s_neg", nearest, nan_in, 0, nan, V},
        {"d_neg", nearest, wide_nan_in, 0, wide_nan, V},
        {"d_add", nearest, wide_nan_in, of(1.0), wide_nan, V},
        {"d_cvt_s", nearest, of(4.123456789123456), 0, of(4.123457f), none},
        {"d_cvt_s", zero_, of(4.123456789123456), 0, of(4.1234565f), none},
        {"d_cvt_s", down, of(-4.123456789123456), 0, of(-4.123457f), none},
        {"d_cvt_s", nearest, of(3.40282348e+38), 0, of(largest), none},
        {"d_cvt_s", up, of(3.40282348e+38), 0, of(infinite), OI},
        {"d_cvt_s", nearest | fs, of(0x1p-1022), 0, 0, UI},
        {"d_cvt_s", up | fs, of(0x1p-1022), 0, of(smallest), UI},
        {"d_cvt_s", down | fs, of(-0x1p-1022), 0, of(-smallest), UI},
        {"d_cvt_s", nearest, wide_nan_in, 0, nan, V},
        {"s_cvt_d", nearest, nan_in, 0, wide_nan, V},
        {"s_cvt_d", nearest, of(smallest), 0, of(1.1754943508222875e-38), none},
        {"w_cvt_s", zero_, of(int32_t(1234567891)), 0, of(1234567800.0f), none},
        {"w_cvt_s", nearest, of(int32_t(-1234567891)), 0, of(-1234568000.0f), none},
        {"w_cvt_s", nearest, 0x7FFFFFFD, 0, of(2147483600.0f), none},
        {"w_cvt_d", down, 0x7FFFFFFF, 0, of(2147483647.0), none},
        {"l_cvt_s", nearest, of(int64_t(1) << 53), 0, of(9007199000000000.0f), none},
        {"l_cvt_s", nearest, of(-(int64_t(1) << 55)), 0, of(-3.6028797e16f), none},
        {"s_cvt_w", nearest, of(4.5f), 0, 4, none},
        {"s_cvt_w", nearest, of(5.5f), 0, 6, none},
        {"s_round_w", up, of(6.5f), 0, 6, none},
        {"s_round_w", down, of(7.5f), 0, 8, none},
        {"s_cvt_w", up, of(4.4f), 0, 5, none},
        {"s_cvt_w", down, of(-4.4f), 0, of(int32_t(-5)), none},
        {"s_cvt_w", up, of(smallest), 0, 1, none},
        {"s_floor_w", up, of(-4.4f), 0, of(int32_t(-5)), none},
        {"s_ceil_w", down, of(4.4f), 0, 5, none},
        {"s_trunc_w", up, of(2147483520.0f), 0, 2147483520, none},
        {"s_cvt_w", nearest, of(-2147483600.0f), 0, 0x80000000, none},
        {"d_cvt_w", nearest, of(2147483647.4), 0, 2147483647, none},
        {"d_cvt_w", down, of(2147483647.6), 0, 2147483647, none},
        {"d_trunc_w", nearest, of(-2147483648.0), 0, 0x80000000, none},
        {"s_cvt_l", nearest, of(9.00719871787e15f), 0, 9007198717870080, none},
        {"d_round_l", up, of(9007199254740991.0), 0, 9007199254740991, none},
        {"d_floor_l", nearest, of(-9007199254740991.0), 0, of(int64_t(-9007199254740991)), none},
    };
    Machine m(kGuest, fpu64_module);
    for (const Row& r : rows) {
        const Outcome got = run(m, m[r.function], r.a, r.b, r.fcr31);
        const bool right = got.bits == r.result && exceptions(got.fcr31) == r.raised;
        if (!right) std::printf("  %s(%llx, %llx), fcr31 %x: %llx and %x\n", r.function, (unsigned long long)r.a, (unsigned long long)r.b, unsigned(r.fcr31), (unsigned long long)got.bits, unsigned(got.fcr31));
        CHECK(right);
    }
}

TEST_CASE(check_values_of_peter_lemon) {
    Machine m(kGuest, fpu64_module);
    const auto gives = [&](const char* function, uint64_t a, uint64_t b, uint64_t result) { CHECK(run(m, m[function], a, b, 0).bits == result); };
    const float f[] = {0.0f, 1234.6789f, 1234.5f, 1234.1234f, -1234.1234f, -1234.5f, -1234.6789f};
    const double d[] = {0.0, 12345678.67891234, 12345678.5, 12345678.12345678, -12345678.12345678, -12345678.5, -12345678.67891234};
    const int32_t round_f[] = {0, 0x4D3, 0x4D2, 0x4D2, -0x4D2, -0x4D2, -0x4D3}, round_d[] = {0, 0xBC614F, 0xBC614E, 0xBC614E, -0xBC614E, -0xBC614E, -0xBC614F};
    const uint32_t quotient_f[] = {0x00000000, 0x3F8004C0, 0x3F800A00, 0xBF800000, 0x3F7FEC02, 0x3F7FF680};           // each by the next one
    const uint64_t quotient_d[] = {0, 0x3FF0000003E3E034, 0x3FF00000082FF1BA, 0xBFF0000000000000, 0x3FEFFFFFEFA01C94, 0x3FEFFFFFF8383F9A};
    for (unsigned k = 0; k < 7; ++k) {
        gives("s_round_w", of(f[k]), 0, of(round_f[k]));
        gives("s_round_l", of(f[k]), 0, of(int64_t(round_f[k])));
        gives("d_round_w", of(d[k]), 0, of(round_d[k]));
        gives("d_round_l", of(d[k]), 0, of(int64_t(round_d[k])));
        if (k == 6) break;
        gives("s_div", of(f[k]), of(f[k + 1]), quotient_f[k]);
        gives("d_div", of(d[k]), of(d[k + 1]), quotient_d[k]);
    }
    gives("s_sqrt", of(f[1]), 0, 0x420C8D50);
    gives("s_sqrt", of(f[2]), 0, 0x420C8AB4);
    gives("s_sqrt", of(f[3]), 0, 0x420C8537);
    gives("d_sqrt", of(d[1]), 0, 0x40AB734899A3F078);
    gives("d_sqrt", of(d[2]), 0, 0x40AB7348964DA78C);
    gives("d_sqrt", of(d[3]), 0, 0x40AB73488F47B4BB);
    gives("l_cvt_d", of(int64_t(12345678)), 0, 0x41678C29C0000000);
    gives("s_cvt_d", of(f[3]), 0, 0x4093487E60000000);
    gives("w_cvt_d", of(int32_t(-1234)), 0, 0xC093480000000000);
    gives("d_cvt_s", of(d[3]), 0, 0x4B3C614E);
    gives("l_cvt_s", of(int64_t(-12345678)), 0, 0xCB3C614E);
    gives("w_cvt_s", of(int32_t(1234)), 0, 0x449A4000);
    gives("d_cvt_l", of(d[4]), 0, 0xFFFFFFFFFF439EB2);
    gives("s_cvt_l", of(f[4]), 0, 0xFFFFFFFFFFFFFB2E);
}

// ---------------------------------------------------------------------------------------------------- FR
static const uint64_t kFill[8] = {0x0000111122223333, 0x4444555566667777, 0x88889999AAAABBBB, 0xCCCCDDDDEEEEFFFF, 0x0011001122332233, 0x4455445566776677, 0x88998899AABBAABB, 0xCCDDCCDDEEFFEEFF};
static void fill(Machine& m) { for (unsigned n = 0; n < 8; ++n) m.ctx.f[n].u64 = kFill[n]; }
static uint64_t extended(uint64_t low) { return uint64_t(int64_t(int32_t(uint32_t(low)))); }

TEST_CASE(moves_with_fr) {
    Machine m(kGuest, fpu64_module);
    fill(m);
    m.ctx.fr = 1;
    m.call("read_words", kBlock);
    for (unsigned n = 0; n < 8; ++n) CHECK(m.read<uint64_t>(kBlock + 8 * n) == extended(kFill[n]));
    m.call("read_longs", kBlock);
    for (unsigned n = 0; n < 8; ++n) CHECK(m.read<uint64_t>(kBlock + 8 * n) == kFill[n]);
    const uint32_t words[4] = {0x33332222, 0x77776666, 0xBBBBAAAA, 0xFFFFEEEE};
    for (unsigned n = 0; n < 4; ++n) m.write<uint32_t>(kBlock + 4 * n, words[n]);
    m.call("write_words", kBlock);
    for (unsigned n = 0; n < 8; ++n) CHECK(m.ctx.f[n].u64 == (n < 4 ? (kFill[n] & 0xFFFFFFFF00000000) | words[n] : kFill[n]));         // mtc1 leaves the upper half

    // FR = 0: an odd word is the upper half of the register before it, a long of an odd number is that register
    fill(m);
    m.ctx.fr = 0;
    m.call("read_words", kBlock);
    for (unsigned n = 0; n < 8; ++n) CHECK(m.read<uint64_t>(kBlock + 8 * n) == extended(n & 1 ? kFill[n - 1] >> 32 : kFill[n]));
    m.call("read_longs", kBlock);
    for (unsigned n = 0; n < 8; ++n) CHECK(m.read<uint64_t>(kBlock + 8 * n) == kFill[n & ~1u]);
    for (unsigned n = 0; n < 4; ++n) m.write<uint32_t>(kBlock + 4 * n, words[n]);
    m.call("write_words", kBlock);
    CHECK(m.ctx.f[0].u64 == 0x7777666633332222);
    CHECK(m.ctx.f[1].u64 == kFill[1]);
    CHECK(m.ctx.f[2].u64 == 0xFFFFEEEEBBBBAAAA);
    CHECK(m.ctx.f[3].u64 == kFill[3]);
    for (unsigned n = 0; n < 8; ++n) m.write<uint64_t>(kBlock + 8 * n, kFill[n]);
    m.call("write_longs", kBlock);                                                                 // to 5 after 4 and to 7 after 6: the later one stays
    const uint64_t after[8] = {kFill[0], kFill[1], kFill[2], kFill[3], kFill[5], kFill[5], kFill[7], kFill[7]};
    for (unsigned n = 0; n < 8; ++n) CHECK(m.ctx.f[n].u64 == after[n]);
}

// The program COP1FullMode of PeterLemon/N64 loads these values; what is in the registers afterwards follows from the moves above.
TEST_CASE(loads_and_stores_with_fr) {
    Machine m(kGuest, fpu64_module);
    const uint32_t words[4] = {0x00000000, 0x11111111, 0x22222222, 0x33333333};
    const uint64_t longs[4] = {0x0000000000000000, 0x0101010110101010, 0x0202020220202020, 0x0303030330303030};
    const auto load = [&](uint8_t fr) {
        m.ctx.fr = fr;
        for (unsigned n = 0; n < 8; ++n) m.ctx.f[n].u64 = 0xDECAFBAD0BADF00D;
        for (unsigned n = 0; n < 4; ++n) { m.write<uint32_t>(kBlock + 4 * n, words[n]); m.write<uint64_t>(kBlock + 16 + 8 * n, longs[n]); }
        m.call("load", kBlock);
    };
    load(1);
    const uint64_t full[8] = {0xDECAFBAD00000000, 0xDECAFBAD11111111, 0xDECAFBAD22222222, 0xDECAFBAD33333333, longs[0], longs[1], longs[2], longs[3]};
    for (unsigned n = 0; n < 8; ++n) CHECK(m.ctx.f[n].u64 == full[n]);
    m.call("store", kBlock);
    for (unsigned n = 0; n < 8; ++n) { CHECK_EQ(m.read<uint32_t>(kBlock + 4 * n), uint32_t(full[n])); CHECK(m.read<uint64_t>(kBlock + 32 + 8 * n) == full[n]); }
    load(0);
    const uint64_t half[8] = {0x1111111100000000, 0xDECAFBAD0BADF00D, 0x3333333322222222, 0xDECAFBAD0BADF00D, longs[1], 0xDECAFBAD0BADF00D, longs[3], 0xDECAFBAD0BADF00D};
    for (unsigned n = 0; n < 8; ++n) CHECK(m.ctx.f[n].u64 == half[n]);
    m.call("store", kBlock);
    for (unsigned n = 0; n < 8; ++n) {
        CHECK_EQ(m.read<uint32_t>(kBlock + 4 * n), uint32_t(n & 1 ? half[n - 1] >> 32 : half[n]));
        CHECK(m.read<uint64_t>(kBlock + 32 + 8 * n) == half[n & ~1u]);
    }
}

// Operations name whole registers: a destination and a second operand are what their number says, a first operand of an odd number is the register before it when FR is 0. The upper half of a single is cleared,
// mov.s copies it.
template <class T> static void check_operations(const char* name) {
    Machine m(kGuest, fpu64_module);
    const uint64_t upper = sizeof(T) == 4 ? 0x0123456700000000 : 0;
    for (const uint8_t fr : {uint8_t(0), uint8_t(1)}) {
        for (auto& f : m.ctx.f) f.u64 = 0xDECAFBAD0BADF00D;
        m.ctx.f[28].u64 = of(T(-10)) | upper;
        m.ctx.f[29].u64 = of(T(10)) | upper;
        m.ctx.f[30].u64 = of(T(16)) | upper;
        m.ctx.f[31].u64 = of(T(-16)) | upper;
        m.ctx.fr = fr;
        m.call(name);
        const T odd = fr ? T(10) : T(-10);                                                         // $29 as the first operand
        const T results[18] = {6, T(odd + 16), -26, -26, T(odd - 16), 6, -160, T(odd * 16), 160, T(-0.625), T(-0.625), T(-0.625), 4, 4, 10, 10, -16, fr ? T(16) : T(-16)};
        for (unsigned n = 0; n < 18; ++n) {
            if (n == 13 && fr) { CHECK(m.ctx.f[n].u64 == (sizeof(T) == 4 ? 0x7FBFFFFFull : 0x7FF7FFFFFFFFFFFFull)); continue; }                            // the root of -16
            CHECK(m.ctx.f[n].u64 == of(results[n]));
        }
        CHECK(m.ctx.f[18].u64 == (of(T(16)) | upper));
        CHECK(m.ctx.f[19].u64 == (of(fr ? T(-16) : T(16)) | upper));
        CHECK(m.ctx.f[20].u64 == 0xDECAFBAD0BADF00D);
    }
}
TEST_CASE(operations_on_singles_with_fr) { check_operations<float>("operations_s"); }
TEST_CASE(operations_on_doubles_with_fr) { check_operations<double>("operations_d"); }

template <class T, class Other> static void check_conversions(const char* name) {
    Machine m(kGuest, fpu64_module);
    for (const uint8_t fr : {uint8_t(0), uint8_t(1)}) {
        for (auto& f : m.ctx.f) f.u64 = 0xDECAFBAD0BADF00D;
        m.ctx.f[24].u64 = 0x0000012311223344;
        m.ctx.f[25].u64 = 0x0000001221223355;
        const uint64_t upper = sizeof(T) == 4 ? 0 : 0x0123456700000000, own = sizeof(T) == 4 ? 0x0123456700000000 : 0;
        m.ctx.f[26].u64 = of(Other(266)) | upper;
        m.ctx.f[27].u64 = of(Other(-266)) | upper;
        m.ctx.f[30].u64 = of(T(16)) | own;
        m.ctx.f[31].u64 = of(T(-16)) | own;
        m.ctx.fr = fr;
        m.call(name);
        CHECK(m.ctx.f[0].u64 == of(T(266)));
        CHECK(m.ctx.f[1].u64 == of(T(fr ? -266 : 266)));
        CHECK(m.ctx.f[2].u64 == of(T(0x12311223344)));
        CHECK(m.ctx.f[3].u64 == of(fr ? T(0x1221223355) : T(0x12311223344)));
        CHECK(m.ctx.f[4].u64 == of(T(0x11223344)));
        CHECK(m.ctx.f[5].u64 == of(fr ? T(0x21223355) : T(0x11223344)));
        for (unsigned n = 6; n < 26; ++n) CHECK(m.ctx.f[n].u64 == (n & 1 && fr ? n < 16 ? 0xFFFFFFF0ull : 0xFFFFFFFFFFFFFFF0ull : 16ull));              // words from 6 to 15, longs from 16
    }
}
TEST_CASE(conversions_to_singles_with_fr) { check_conversions<float, double>("conversions_s"); }
TEST_CASE(conversions_to_doubles_with_fr) { check_conversions<double, float>("conversions_d"); }

TEST_CASE(comparisons_with_fr) {
    Machine m(kGuest, fpu64_module);
    const uint64_t registers[6] = {0x0000000022223333, 0, 0x1111111122223333, 0, 0x2222222212345678, 0x2222222222345678};
    for (unsigned n = 0; n < 6; ++n) m.ctx.f[n].u64 = registers[n];
    const uint32_t expected[2][4] = {{1, 1, 0, 0}, {1, 0, 0, 1}};                                  // FR 0: 5 is 4 as the first operand, and itself as the second. $5 with itself: not equal
    for (const uint8_t fr : {uint8_t(0), uint8_t(1)}) {
        m.ctx.fr = fr;
        m.call("half_compares", kBlock);
        for (unsigned k = 0; k < 4; ++k) CHECK_EQ(m.read<uint32_t>(kBlock + 4 * k), expected[fr][k]);
    }
}

// ---------------------------------------------------------------------------------------------------- functions
TEST_CASE(branches) {
    Machine m(kGuest, fpu64_module);
    struct { const char* name; bool when, likely; } const kinds[] = {{"branch_f", false, false}, {"branch_t", true, false}, {"branch_fl", false, true}, {"branch_tl", true, true}};
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const auto& k : kinds) for (const auto& [a, b] : {std::pair{1.0f, 1.0f}, std::pair{1.0f, 2.0f}, std::pair{nan, nan}, std::pair{0.0f, -0.0f}}) {
        const bool taken = (a == b) == k.when;
        CHECK_EQ(m.call(k.name, a, b), (taken ? 1u : 0u) + (taken || !k.likely ? 100u : 0u));
    }
}

// 1 + 2^-30, -1 - 2^-30, 2.5, the root of 2 and 2^24 + 1 in every mode, by hand
static const uint32_t kModes[4][6] = {
    {0x3F800000, 0xBF800000, 2, 0x3FB504F3, 0x4B800000, 0},
    {0x3F800000, 0xBF800000, 2, 0x3FB504F3, 0x4B800000, 1},
    {0x3F800001, 0xBF800000, 3, 0x3FB504F4, 0x4B800001, 2},
    {0x3F800000, 0xBF800001, 2, 0x3FB504F3, 0x4B800000, 3}};
TEST_CASE(modes_in_one_function) {
    Machine m(kGuest, fpu64_module);
    m.call("all_modes", kBlock);
    for (unsigned mode = 0; mode < 4; ++mode) for (unsigned k = 0; k < 6; ++k) CHECK_EQ(m.read<uint32_t>(kBlock + 24 * mode + 4 * k), kModes[mode][k]);
    // A function that leaves its mode set: the host has its own again, and the next function of the guest finds the guest's
    volatile float one = 1.0f, little = 0x1p-30f;
    for (unsigned mode = 0; mode < 4; ++mode) {
        const float sum = m.call<float>("changed_mode", 1.0f, 0x1p-30f, mode);
        CHECK_EQ(fpu::bits(sum), kModes[mode][0]);
        const float hosts = one + little;
        CHECK_EQ(fpu::bits(hosts), 0x3F800000u);
        CHECK_EQ(m.ctx.fcr31, mode);
    }
    m.call<float>("changed_mode", 1.0f, 1.0f, 0u);
}

TEST_CASE(as_a_compiler_writes_it) {
    Machine m(kGuest, fpu64_module);
    CHECK_EQ(m.call("to_unsigned", 0.0f), 0u);
    CHECK_EQ(m.call("to_unsigned", 3.99f), 3u);
    CHECK_EQ(m.call("to_unsigned", 2147483520.0f), 2147483520u);
    CHECK_EQ(m.call("to_unsigned", 2147483648.0f), 2147483648u);
    CHECK_EQ(m.call("to_unsigned", 3000000000.0f), 3000000000u);
    CHECK_EQ(m.call("to_unsigned", 4294967040.0f), 4294967040u);
    CHECK_EQ(m.call("to_unsigned", 4294967296.0f), 0xFFFFFFFFu);
    CHECK_EQ(m.call("to_unsigned", -1.0f), 0xFFFFFFFFu);
    for (unsigned k = 0; k < 5; ++k) m.write<double>(kBlock + 8 * k, k * 0.5 + 1);
    CHECK(m.call<double>("average", kBlock, 5) == 2.0);
    CHECK(m.call<double>("average", kBlock, 1) == 1.0);
    CHECK(m.call<double>("average", kBlock, 0) == 0.0);
    m.call("control_registers", kBlock);
    CHECK_EQ(m.read<uint32_t>(kBlock), 0xA00u);
    CHECK(m.read<uint64_t>(kBlock + 8) == 0x0181F07C);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(recorded_by_n64_systemtest);
RUN(check_values_of_peter_lemon);
RUN(moves_with_fr);
RUN(loads_and_stores_with_fr);
RUN(operations_on_singles_with_fr);
RUN(operations_on_doubles_with_fr);
RUN(conversions_to_singles_with_fr);
RUN(conversions_to_doubles_with_fr);
RUN(comparisons_with_fr);
RUN(branches);
RUN(modes_in_one_function);
RUN(as_a_compiler_writes_it);
TEST_MAIN_END
