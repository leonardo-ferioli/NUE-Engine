// The functions of ops/fpu.hpp by themselves, against floating point worked out with whole numbers (fpu_reference.hpp): every pair of 54 singles and of 58 doubles at the edges of the format, and 200000 random
// pairs, in the four rounding modes, with FS and without it, for both processors. What the registers do is the business of test_fpu_vr4300 and test_fpu_allegrex.
#include "nue_legacy/mips/ops/fpu.hpp"

#include "fpu_reference.hpp"
#include "nue_test.h"

#include <type_traits>
#include <utility>

using namespace nue::legacy::mips;
namespace fpu = nue::legacy::mips::ops::fpu;
namespace reference = fpu_reference;

template <class Context> constexpr reference::Console console = std::is_same_v<Context, AllegrexContext> ? reference::Console::psp : reference::Console::nintendo64;
template <class T> constexpr reference::Shape shape = sizeof(T) == 4 ? reference::kSingle : reference::kDouble;

// The operation in the guest's modes, and the exceptions that it left in both places of fcr31.
template <class Context, class Do> static uint64_t with_modes(uint32_t fcr31, uint32_t* raised, Do&& work) {
    Context ctx;
    fpu::set_control(ctx, fcr31);
    const uint64_t v = work(ctx);
    set_float_modes(0);
    *raised = ctx.fcr31 >> 12 & 31;
    if ((ctx.fcr31 >> 2 & 31) != *raised || ((ctx.fcr31 ^ fcr31) & 0x01000003)) *raised = 0xFF;
    return v;
}

template <class Context, class T> static void look(reference::Tally& tally, uint64_t a, uint64_t b, uint32_t fcr31) {
    const T x = fpu::number<T>(fpu::Bits<T>(a)), y = fpu::number<T>(fpu::Bits<T>(b));
    uint32_t raised;
    const auto check = [&](const char* what, char symbol, auto&& work) {
        const uint64_t got = with_modes<Context>(fcr31, &raised, [&](Context& ctx) { return uint64_t(fpu::bits(work(ctx))); });
        const reference::Result expected = reference::calculate(shape<T>, console<Context>, symbol, a, b, fcr31);
        tally.see(what, a, b, fcr31, got, expected.bits, raised, expected.exceptions);
    };
    check("add", '+', [&](Context& ctx) { return fpu::add(ctx, x, y); });
    check("subtract", '-', [&](Context& ctx) { return fpu::subtract(ctx, x, y); });
    check("multiply", '*', [&](Context& ctx) { return fpu::multiply(ctx, x, y); });
    check("divide", '/', [&](Context& ctx) { return fpu::divide(ctx, x, y); });
    check("root", 'r', [&](Context& ctx) { return fpu::root(ctx, x); });
}
template <class Context, class T, class Operands> static void arithmetic(const Operands& operands) {
    reference::Tally tally;
    for (uint32_t mode = 0; mode < 4; ++mode) for (const uint32_t fs : {0u, kFcr31Flush}) {
        for (const auto a : operands) for (const auto b : operands) look<Context, T>(tally, a, b, mode | fs);
        reference::Random random;
        for (unsigned k = 0; k < 200000 / 8; ++k) {
            uint64_t a, b;
            random.pair(shape<T>, &a, &b);
            look<Context, T>(tally, a, b, mode | fs);
        }
    }
    CHECK(tally.looked > 800000);
    CHECK_EQ(tally.wrong, 0u);
}
TEST_CASE(singles_of_the_nintendo_64) { arithmetic<Vr4300Context, float>(reference::kSingles); }
TEST_CASE(doubles_of_the_nintendo_64) { arithmetic<Vr4300Context, double>(reference::kDoubles); }
TEST_CASE(singles_of_the_psp) { arithmetic<AllegrexContext, float>(reference::kSingles); }

// abs and neg: the Nintendo 64 calculates, the PSP changes a bit.
TEST_CASE(signs) {
    uint32_t raised;
    for (const uint32_t v : reference::kSingles) {
        const float x = fpu::number<float>(v);
        const bool nan = reference::nan(reference::kSingle, v);
        CHECK_EQ(with_modes<Vr4300Context>(0, &raised, [&](auto& ctx) { return fpu::bits(fpu::absolute(ctx, x)); }), uint64_t(nan ? 0x7FBFFFFFu : v & 0x7FFFFFFFu));
        CHECK_EQ(raised, nan ? 16u : 0u);
        CHECK_EQ(with_modes<Vr4300Context>(0, &raised, [&](auto& ctx) { return fpu::bits(fpu::negative(ctx, x)); }), uint64_t(nan ? 0x7FBFFFFFu : v ^ 0x80000000u));
        CHECK_EQ(raised, nan ? 16u : 0u);
        CHECK_EQ(with_modes<AllegrexContext>(kFcr31Flush, &raised, [&](auto& ctx) { return fpu::bits(fpu::absolute(ctx, x)); }), uint64_t(v & 0x7FFFFFFFu));
        CHECK_EQ(raised, 0u);
        CHECK_EQ(with_modes<AllegrexContext>(kFcr31Flush, &raised, [&](auto& ctx) { return fpu::bits(fpu::negative(ctx, x)); }), uint64_t(v ^ 0x80000000u));
        CHECK_EQ(raised, 0u);
    }
    for (const uint64_t v : reference::kDoubles) {
        const double x = fpu::number<double>(v);
        const bool nan = reference::nan(reference::kDouble, v);
        CHECK(with_modes<Vr4300Context>(0, &raised, [&](auto& ctx) { return fpu::bits(fpu::absolute(ctx, x)); }) == (nan ? 0x7FF7FFFFFFFFFFFFull : v & ~(1ull << 63)));
        CHECK(with_modes<Vr4300Context>(0, &raised, [&](auto& ctx) { return fpu::bits(fpu::negative(ctx, x)); }) == (nan ? 0x7FF7FFFFFFFFFFFFull : v ^ 1ull << 63));
    }
}

template <class Context, class T> static void to_whole(reference::Tally& tally, uint64_t v) {
    const T x = fpu::number<T>(fpu::Bits<T>(v));
    uint32_t raised;
    for (uint32_t host = 0; host < 4; ++host) {                                                    // the mode in fcr31 must not matter where the instruction has its own
        for (unsigned mode = 0; mode < 4; ++mode) {
            const reference::Result word = reference::to_whole(shape<T>, v, 32, mode), longword = reference::to_whole(shape<T>, v, 64, mode);
            uint64_t got = with_modes<Context>(host, &raised, [&](Context& ctx) { return uint32_t(fpu::round_to<int32_t>(ctx, x, mode)); });
            tally.see("round_to<int32_t>", v, mode, host, got, word.bits, raised, word.exceptions);
            got = with_modes<Context>(host, &raised, [&](Context& ctx) { return uint64_t(fpu::round_to<int64_t>(ctx, x, mode)); });
            tally.see("round_to<int64_t>", v, mode, host, got, longword.bits, raised, longword.exceptions);
            if (mode != 1) continue;
            got = with_modes<Context>(host, &raised, [&](Context& ctx) { return uint32_t(fpu::truncate<int32_t>(ctx, x)); });
            tally.see("truncate<int32_t>", v, mode, host, got, word.bits, raised, word.exceptions);
            got = with_modes<Context>(host, &raised, [&](Context& ctx) { return uint64_t(fpu::truncate<int64_t>(ctx, x)); });
            tally.see("truncate<int64_t>", v, mode, host, got, longword.bits, raised, longword.exceptions);
        }
    }
}
TEST_CASE(to_whole_numbers) {
    reference::Tally tally;
    for (const uint32_t v : reference::kSingles) { to_whole<Vr4300Context, float>(tally, v); to_whole<AllegrexContext, float>(tally, v); }
    for (const uint64_t v : reference::kDoubles) to_whole<Vr4300Context, double>(tally, v);
    // Around the ends of the 32-bit range, and halves, whose neighbours are what the four modes tell apart
    for (const double base : {0.0, 1.0, 2.0, 3.0, 1234.0, 2147483646.0, 2147483647.0, 2147483648.0, 4294967296.0, 4503599627370495.0})
        for (const double rest : {0.0, 0.25, 0.4999999, 0.5, 0.5000001, 0.75}) for (const double sign : {1.0, -1.0}) {
            to_whole<Vr4300Context, double>(tally, fpu::bits(sign * (base + rest)));
            to_whole<AllegrexContext, float>(tally, fpu::bits(float(sign * (base + rest))));
        }
    reference::Random random;
    for (unsigned k = 0; k < 20000; ++k) {
        const uint64_t v = random.next();
        to_whole<Vr4300Context, double>(tally, (v & 0x800FFFFFFFFFFFFFull) | (1020 + (v >> 52) % 66) << 52);
        to_whole<AllegrexContext, float>(tally, uint32_t(v & 0x807FFFFF) | uint32_t(124 + (v >> 32) % 66) << 23);
    }
    CHECK(tally.looked > 1000000);
    CHECK_EQ(tally.wrong, 0u);
}

TEST_CASE(from_whole_numbers) {
    reference::Tally tally;
    const auto look = [&](int64_t v) {
        for (uint32_t mode = 0; mode < 4; ++mode) {
            uint32_t raised;
            uint64_t got = with_modes<Vr4300Context>(mode, &raised, [&](auto&) { return fpu::bits(fpu::to_float(v)); });
            tally.see("to_float(int64_t)", uint64_t(v), 0, mode, got, reference::from_whole(reference::kSingle, v, mode).bits, raised, 0);
            got = with_modes<Vr4300Context>(mode, &raised, [&](auto&) { return fpu::bits(fpu::to_double(v)); });
            tally.see("to_double(int64_t)", uint64_t(v), 0, mode, got, reference::from_whole(reference::kDouble, v, mode).bits, raised, 0);
            const int32_t w = int32_t(uint32_t(uint64_t(v)));
            got = with_modes<AllegrexContext>(mode, &raised, [&](auto&) { return fpu::bits(fpu::to_float(w)); });
            tally.see("to_float(int32_t)", uint64_t(v), 0, mode, got, reference::from_whole(reference::kSingle, w, mode).bits, raised, 0);
            got = with_modes<Vr4300Context>(mode, &raised, [&](auto&) { return fpu::bits(fpu::to_double(w)); });
            tally.see("to_double(int32_t)", uint64_t(v), 0, mode, got, reference::from_whole(reference::kDouble, w, mode).bits, raised, 0);
        }
    };
    for (unsigned k = 0; k < 64; ++k) for (const int64_t near_it : {-3, -1, 0, 1, 3}) { look(int64_t((uint64_t(1) << k) + uint64_t(near_it))); look(int64_t(uint64_t(near_it) - (uint64_t(1) << k))); }
    reference::Random random;
    for (unsigned k = 0; k < 20000; ++k) look(int64_t(random.next()) >> (random.next() % 64));
    CHECK_EQ(tally.wrong, 0u);
}

TEST_CASE(between_singles_and_doubles) {
    reference::Tally tally;
    uint32_t raised;
    const auto narrow = [&](uint64_t v) {
        for (uint32_t mode = 0; mode < 4; ++mode) for (const uint32_t fs : {0u, kFcr31Flush}) {
            const uint64_t got = with_modes<Vr4300Context>(mode | fs, &raised, [&](auto& ctx) { return fpu::bits(fpu::narrow(ctx, fpu::number<double>(v))); });
            const reference::Result expected = reference::narrow(v, mode | fs);
            tally.see("narrow", v, 0, mode | fs, got, expected.bits, raised, expected.exceptions);
        }
    };
    const auto widen = [&](uint32_t v) {
        const uint64_t got = with_modes<Vr4300Context>(2, &raised, [&](auto& ctx) { return fpu::bits(fpu::widen(ctx, fpu::number<float>(v))); });
        const reference::Result expected = reference::widen(v);
        tally.see("widen", v, 0, 2, got, expected.bits, raised, expected.exceptions);
    };
    for (const uint64_t v : reference::kDoubles) narrow(v);
    for (const uint32_t v : reference::kSingles) widen(v);
    reference::Random random;
    for (unsigned k = 0; k < 50000; ++k) {
        const uint64_t v = random.next();
        narrow(v);
        narrow((v & 0x800FFFFFFFFFFFFFull) | (890 + (v >> 52) % 12) << 52);                    // about the smallest normal single, 2^-126: the exponent field 897
        narrow((v & 0x800FFFFFE0000000ull) | 0x10000000 | (895 + (v >> 52) % 4) << 52);          // in the middle between two singles
        widen(uint32_t(v >> 32));
    }
    CHECK_EQ(tally.wrong, 0u);
}

template <unsigned condition, class Context, class T> static void compare(reference::Tally& tally, uint64_t a, uint64_t b) {
    for (const uint32_t before : {0u, kFcr31Condition}) {
        uint32_t raised, after = 0;
        const uint64_t got = with_modes<Context>(before | kFcr31Flush | 2, &raised, [&](Context& ctx) {
            fpu::compare<condition>(ctx, fpu::number<T>(fpu::Bits<T>(a)), fpu::number<T>(fpu::Bits<T>(b)));
            after = ctx.fcr31;
            return uint64_t(ctx.fcr31 >> 23 & 1);
        });
        const reference::Result expected = reference::compare(shape<T>, condition, a, b);
        tally.see(expected.bits ? "a comparison that is true" : "a comparison that is not", a, b, condition, got, expected.bits, raised, expected.exceptions);
        CHECK((after & 0x01000FFFu & ~0x7Cu) == (kFcr31Flush | 2));                              // the rest of the register stays
    }
}
template <class Context, class T, unsigned... condition> static void compare_all(reference::Tally& tally, uint64_t a, uint64_t b, std::integer_sequence<unsigned, condition...>) {
    (compare<condition, Context, T>(tally, a, b), ...);
}
TEST_CASE(comparisons) {
    reference::Tally tally;
    constexpr auto all = std::make_integer_sequence<unsigned, 16>();
    for (const uint32_t a : reference::kSingles) for (const uint32_t b : reference::kSingles) { compare_all<Vr4300Context, float>(tally, a, b, all); compare_all<AllegrexContext, float>(tally, a, b, all); }
    for (const uint64_t a : reference::kDoubles) for (const uint64_t b : reference::kDoubles) compare_all<Vr4300Context, double>(tally, a, b, all);
    CHECK(tally.looked > 200000);
    CHECK_EQ(tally.wrong, 0u);
}

// What cannot be written, what cannot be read. The revisions and the masks: n64-systemtest (CFC1CTC1_0, CFC1CTC1_31) and pspautotests (cpu/fpu/fcr).
TEST_CASE(control_registers) {
    Vr4300Context n64;
    AllegrexContext psp;
    CHECK_EQ(fpu::control(n64, 0), 0xA00u);
    CHECK_EQ(fpu::control(psp, 0), 0x3351u);
    CHECK_EQ(fpu::control(psp, 25), 0u);
    for (const uint32_t v : {0u, 3u, 0xFFFFFFFFu, 0x01000800u, 0x00000E00u, 0x7Cu}) {
        fpu::set_control(n64, v);
        fpu::set_control(psp, v);
        CHECK_EQ(fpu::control(n64, 31), v & 0x0183FFFFu);
        CHECK_EQ(fpu::control(psp, 31), v & 0x0181FFFFu);
    }
    set_float_modes(0);
    fpu::set_condition(n64, true);
    CHECK_EQ(fpu::control(n64, 31), 0x0080007Cu);
}

// A comparison with its branch right behind it (PSP): the branch gets the condition from before, everybody after it the new one.
TEST_CASE(a_branch_too_early) {
    AllegrexContext ctx;
    for (const bool before : {false, true}) for (const bool result : {false, true}) {
        fpu::set_condition(ctx, before);
        fpu::compare_before_branch<2>(ctx, 1.0f, result ? 1.0f : 2.0f);
        CHECK_EQ(fpu::control(ctx, 31), result ? 0x800000u : 0u);                               // cfc1 there sees the new one
        CHECK_EQ(fpu::condition_behind_compare(ctx), before);
        CHECK_EQ(ctx.fcr31, result ? 0x800000u : 0u);
        CHECK_EQ(fpu::condition_behind_compare(ctx), result);                                    // reached by a jump
    }
}

TEST_MAIN_BEGIN
RUN(singles_of_the_nintendo_64);
RUN(doubles_of_the_nintendo_64);
RUN(singles_of_the_psp);
RUN(signs);
RUN(to_whole_numbers);
RUN(from_whole_numbers);
RUN(between_singles_and_doubles);
RUN(comparisons);
RUN(control_registers);
RUN(a_branch_too_early);
TEST_MAIN_END
