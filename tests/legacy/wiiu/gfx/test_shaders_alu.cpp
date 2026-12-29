// Each arithmetic operation against a reference written from its description, over numbers that make trouble: zeros of both signs, infinities, NaN, the ends of the integers.
#include "test_shaders_kit.hpp"

#include <cmath>
#include <functional>
#include <limits>

using namespace shaders_kit;

static constexpr float kInf = std::numeric_limits<float>::infinity(), kNan = std::numeric_limits<float>::quiet_NaN();
static const std::vector<float> kFloats = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 2.5f, -2.5f, 3.75f, -7.0f, 1e-20f, 1e20f, -3e38f, 65535.5f, kInf, -kInf, kNan};
static const std::vector<uint32_t> kIntegers = {0, 1, 2, 7, 31, 32, 33, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFF, 0xFFFFFFF9, 0x12345678, 65536};

using Reference = std::function<uint32_t(uint32_t, uint32_t)>;
static bool same(uint32_t got, uint32_t expected, bool is_float) {
    if (got == expected) return true;
    return is_float && std::isnan(number(got)) && std::isnan(number(expected));        // which NaN is not said anywhere
}

// One program runs over all pairs. Gives how many results are not those of the reference.
static uint32_t compare(const char* name, uint32_t code, const std::vector<uint32_t>& values, bool is_float, const Reference& expected, uint32_t print = 4) {
    Program p;
    p.alu({{op(code, x(1), r(0, 0), r(0, 1))}});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    uint32_t wrong = 0;
    for (const uint32_t a : values) {
        for (const uint32_t b : values) {
            m.call.inputs[0] = {a, b, 0, 0};
            if (!m.run()) return 0xFFFFFFFF;
            const uint32_t e = expected(a, b);
            if (!same(m.word(0, 0), e, is_float) && wrong++ < print) std::printf("  %s(%08X, %08X) = %08X, not %08X\n", name, a, b, m.word(0, 0), e);
        }
    }
    return wrong;
}
static void pairs(const char* name, uint32_t code, const std::vector<uint32_t>& values, bool is_float, const Reference& expected) { CHECK_EQ(compare(name, code, values, is_float, expected), 0u); }
static std::vector<uint32_t> words_of(const std::vector<float>& v) { std::vector<uint32_t> w; for (const float f : v) w.push_back(bits(f)); return w; }

TEST_CASE(a_wrong_reference_is_noticed) {
    // The comparison can fail: neighbours of an instruction, which differ from it in a few of the numbers only.
    const std::vector<uint32_t> v = words_of(kFloats);
    CHECK_EQ(compare("MUL", op2::MUL, v, true, [](uint32_t a, uint32_t b) { return bits(number(a) * number(b)); }, 0), 36u);       // 0 * infinity, 0 * NaN, and the sign of a product that is 0
    CHECK_EQ(compare("AND_INT", op2::AND_INT, kIntegers, false, [](uint32_t a, uint32_t b) { return a & b & ~1u; }, 0), 64u);      // eight of the numbers are odd
}

TEST_CASE(sums_and_products) {
    const auto f = [](float (*fn)(float, float)) { return Reference([fn](uint32_t a, uint32_t b) { return bits(fn(number(a), number(b))); }); };
    const std::vector<uint32_t> v = words_of(kFloats);
    pairs("ADD", op2::ADD, v, true, f([](float a, float b) { return a + b; }));
    pairs("MUL", op2::MUL, v, true, f([](float a, float b) { return a == 0 || b == 0 ? 0.0f : a * b; }));
    pairs("MUL_IEEE", op2::MUL_IEEE, v, true, f([](float a, float b) { return a * b; }));
    pairs("MAX", op2::MAX, v, true, f([](float a, float b) { return a >= b ? a : b; }));
    pairs("MIN", op2::MIN, v, true, f([](float a, float b) { return a < b ? a : b; }));
    // Of two zeros, and with a NaN of either side, any rule of Direct3D 10 is as good; the evaluator follows IEEE.
    std::vector<uint32_t> plain;
    for (const float x : {1.0f, -1.0f, 0.0f, 2.5f, -7.0f, kInf, -kInf, kNan}) plain.push_back(bits(x));
    pairs("MAX_DX10", op2::MAX_DX10, plain, true, f([](float a, float b) { return std::fmax(a, b); }));
    pairs("MIN_DX10", op2::MIN_DX10, plain, true, f([](float a, float b) { return std::fmin(a, b); }));
}

TEST_CASE(roundings) {
    const auto f = [](float (*fn)(float)) { return Reference([fn](uint32_t a, uint32_t) { return bits(fn(number(a))); }); };
    std::vector<uint32_t> v;
    for (const float x : {0.0f, 0.5f, 1.5f, 2.5f, -0.5f, -1.5f, -2.25f, 7.0f, 1e20f, 65535.5f}) v.push_back(bits(x));
    pairs("FRACT", op2::FRACT, v, true, f([](float a) { return a - std::floor(a); }));
    pairs("TRUNC", op2::TRUNC, v, true, f([](float a) { return std::trunc(a); }));
    pairs("CEIL", op2::CEIL, v, true, f([](float a) { return std::ceil(a); }));
    pairs("FLOOR", op2::FLOOR, v, true, f([](float a) { return std::floor(a); }));
    pairs("RNDNE", op2::RNDNE, v, true, f([](float a) { return std::nearbyint(a); }));
    pairs("MOV", op2::MOV, words_of(kFloats), false, [](uint32_t a, uint32_t) { return a; });
    pairs("MOV", op2::MOV, kIntegers, false, [](uint32_t a, uint32_t) { return a; });
}

TEST_CASE(comparisons_of_floats) {
    const std::vector<uint32_t> v = words_of(kFloats);
    const struct { const char* name; uint32_t set, set_int, pred; bool (*fn)(float, float); } kTests[] = {
        {"SETE", op2::SETE, op2::SETE_DX10, op2::PRED_SETE, [](float a, float b) { return a == b; }},
        {"SETGT", op2::SETGT, op2::SETGT_DX10, op2::PRED_SETGT, [](float a, float b) { return a > b; }},
        {"SETGE", op2::SETGE, op2::SETGE_DX10, op2::PRED_SETGE, [](float a, float b) { return a >= b; }},
        {"SETNE", op2::SETNE, op2::SETNE_DX10, op2::PRED_SETNE, [](float a, float b) { return !(a == b); }},
    };
    for (const auto& t : kTests) {
        pairs(t.name, t.set, v, false, [&](uint32_t a, uint32_t b) { return t.fn(number(a), number(b)) ? bits(1) : 0; });
        pairs(t.name, t.set_int, v, false, [&](uint32_t a, uint32_t b) { return t.fn(number(a), number(b)) ? 0xFFFFFFFF : 0; });
        pairs(t.name, t.pred, v, false, [&](uint32_t a, uint32_t b) { return t.fn(number(a), number(b)) ? 0 : bits(1); });     // what a predicate leaves: 0 goes on
    }
}

TEST_CASE(comparisons_of_integers) {
    const struct { const char* name; uint32_t set, pred; bool (*fn)(uint32_t, uint32_t); } kTests[] = {
        {"SETE_INT", op2::SETE_INT, op2::PRED_SETE_INT, [](uint32_t a, uint32_t b) { return a == b; }},
        {"SETGT_INT", op2::SETGT_INT, op2::PRED_SETGT_INT, [](uint32_t a, uint32_t b) { return int32_t(a) > int32_t(b); }},
        {"SETGE_INT", op2::SETGE_INT, op2::PRED_SETGE_INT, [](uint32_t a, uint32_t b) { return int32_t(a) >= int32_t(b); }},
        {"SETNE_INT", op2::SETNE_INT, op2::PRED_SETNE_INT, [](uint32_t a, uint32_t b) { return a != b; }},
        {"SETGT_UINT", op2::SETGT_UINT, op2::PRED_SETGT_UINT, [](uint32_t a, uint32_t b) { return a > b; }},
        {"SETGE_UINT", op2::SETGE_UINT, op2::PRED_SETGE_UINT, [](uint32_t a, uint32_t b) { return a >= b; }},
    };
    for (const auto& t : kTests) {
        pairs(t.name, t.set, kIntegers, false, [&](uint32_t a, uint32_t b) { return t.fn(a, b) ? 0xFFFFFFFF : 0; });
        pairs(t.name, t.pred, kIntegers, false, [&](uint32_t a, uint32_t b) { return t.fn(a, b) ? 0 : bits(1); });
    }
}

TEST_CASE(counters_of_predicates) {
    // _PUSH: src0 counts how many conditions a pixel is behind; 0 takes the test (of src1 against 0), others go one deeper.
    std::vector<uint32_t> v;
    for (const float x : {0.0f, 1.0f, 2.0f, -1.0f, 0.5f}) v.push_back(bits(x));
    pairs("PRED_SETGT_PUSH", op2::PRED_SETGT_PUSH, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && number(b) > 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETE_PUSH", op2::PRED_SETE_PUSH, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && number(b) == 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETGE_PUSH", op2::PRED_SETGE_PUSH, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && number(b) >= 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETNE_PUSH", op2::PRED_SETNE_PUSH, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && number(b) != 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETE_PUSH_INT", op2::PRED_SETE_PUSH_INT, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && b == 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETGT_PUSH_INT", op2::PRED_SETGT_PUSH_INT, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && int32_t(b) > 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETGE_PUSH_INT", op2::PRED_SETGE_PUSH_INT, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && int32_t(b) >= 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETNE_PUSH_INT", op2::PRED_SETNE_PUSH_INT, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && b != 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETLT_PUSH_INT", op2::PRED_SETLT_PUSH_INT, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && int32_t(b) < 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SETLE_PUSH_INT", op2::PRED_SETLE_PUSH_INT, v, false, [](uint32_t a, uint32_t b) { return number(a) == 0 && int32_t(b) <= 0 ? 0 : bits(number(a) + 1); });
    pairs("PRED_SET_INV", op2::PRED_SET_INV, v, false, [](uint32_t a, uint32_t) { return number(a) == 1 ? 0 : number(a) == 0 ? bits(1) : a; });
    pairs("PRED_SET_POP", op2::PRED_SET_POP, v, false, [](uint32_t a, uint32_t b) { return number(a) <= number(b) ? 0 : bits(number(a) - number(b)); });
    pairs("PRED_SET_RESTORE", op2::PRED_SET_RESTORE, v, false, [](uint32_t a, uint32_t) { return number(a) == 0 ? 0 : a; });
    pairs("PRED_SET_CLR", op2::PRED_SET_CLR, v, false, [](uint32_t, uint32_t) { return 0x7F7FFFFF; });
}

TEST_CASE(whole_numbers) {
    const std::vector<uint32_t>& v = kIntegers;
    pairs("AND_INT", op2::AND_INT, v, false, [](uint32_t a, uint32_t b) { return a & b; });
    pairs("OR_INT", op2::OR_INT, v, false, [](uint32_t a, uint32_t b) { return a | b; });
    pairs("XOR_INT", op2::XOR_INT, v, false, [](uint32_t a, uint32_t b) { return a ^ b; });
    pairs("NOT_INT", op2::NOT_INT, v, false, [](uint32_t a, uint32_t) { return ~a; });
    pairs("ADD_INT", op2::ADD_INT, v, false, [](uint32_t a, uint32_t b) { return a + b; });
    pairs("SUB_INT", op2::SUB_INT, v, false, [](uint32_t a, uint32_t b) { return a - b; });
    pairs("MAX_INT", op2::MAX_INT, v, false, [](uint32_t a, uint32_t b) { return int32_t(a) > int32_t(b) ? a : b; });
    pairs("MIN_INT", op2::MIN_INT, v, false, [](uint32_t a, uint32_t b) { return int32_t(a) < int32_t(b) ? a : b; });
    pairs("MAX_UINT", op2::MAX_UINT, v, false, [](uint32_t a, uint32_t b) { return a > b ? a : b; });
    pairs("MIN_UINT", op2::MIN_UINT, v, false, [](uint32_t a, uint32_t b) { return a < b ? a : b; });
    // More than 31 places leave nothing, or the sign.
    pairs("LSHL_INT", op2::LSHL_INT, v, false, [](uint32_t a, uint32_t b) { return b > 31 ? 0 : a << b; });
    pairs("LSHR_INT", op2::LSHR_INT, v, false, [](uint32_t a, uint32_t b) { return b > 31 ? 0 : a >> b; });
    pairs("ASHR_INT", op2::ASHR_INT, v, false, [](uint32_t a, uint32_t b) { return uint32_t(int32_t(a) >> (b > 31 ? 31 : b)); });
    pairs("MULLO_INT", op2::MULLO_INT, v, false, [](uint32_t a, uint32_t b) { return a * b; });
    pairs("MULLO_UINT", op2::MULLO_UINT, v, false, [](uint32_t a, uint32_t b) { return a * b; });
    pairs("MULHI_INT", op2::MULHI_INT, v, false, [](uint32_t a, uint32_t b) { return uint32_t(uint64_t(int64_t(int32_t(a)) * int32_t(b)) >> 32); });
    pairs("MULHI_UINT", op2::MULHI_UINT, v, false, [](uint32_t a, uint32_t b) { return uint32_t(uint64_t(a) * b >> 32); });
    pairs("RECIP_UINT", op2::RECIP_UINT, v, false, [](uint32_t a, uint32_t) { return a ? 0xFFFFFFFFu / a : 0xFFFFFFFFu; });
}

TEST_CASE(conversions) {
    const std::vector<uint32_t> v = words_of({0.0f, -0.0f, 0.9f, -0.9f, 1.5f, -1.5f, 2147483520.0f, 2147483648.0f, -2147483648.0f, -3e9f, 4294967040.0f, 4294967296.0f, 1e20f, kInf, -kInf, kNan});
    pairs("FLT_TO_INT", op2::FLT_TO_INT, v, false, [](uint32_t a, uint32_t) {
        const double x = number(a);
        return std::isnan(x) ? 0 : x >= 2147483647.0 ? 0x7FFFFFFF : x <= -2147483648.0 ? 0x80000000 : uint32_t(int32_t(x));
    });
    pairs("FLT_TO_UINT", op2::FLT_TO_UINT, v, false, [](uint32_t a, uint32_t) {
        const double x = number(a);
        return std::isnan(x) || x <= 0 ? 0 : x >= 4294967295.0 ? 0xFFFFFFFF : uint32_t(x);
    });
    pairs("INT_TO_FLT", op2::INT_TO_FLT, kIntegers, false, [](uint32_t a, uint32_t) { return bits(float(int32_t(a))); });
    pairs("UINT_TO_FLT", op2::UINT_TO_FLT, kIntegers, false, [](uint32_t a, uint32_t) { return bits(float(a)); });
}

// Operations that are close to the right number, and what they give at the ends.
static void close_to(const char* name, uint32_t code, const std::vector<std::pair<float, float>>& values, float tolerance) {
    Program p;
    p.alu({{op(code, x(1), r(0, 0))}});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    for (const auto& [in, expected] : values) {
        m.call.inputs[0] = floats(in);
        if (!m.run()) return;
        const float got = m.number(0, 0);
        const bool good = got == expected || (std::isnan(got) && std::isnan(expected)) || std::fabs(got - expected) <= std::fabs(expected) * tolerance + tolerance;
        CHECK(good);
        if (!good) std::printf("  %s(%g) = %g, not %g\n", name, in, got, expected);
    }
}

TEST_CASE(transcendental) {
    constexpr float kMax = std::numeric_limits<float>::max();
    close_to("EXP_IEEE", op2::EXP_IEEE, {{0, 1}, {1, 2}, {-3, 0.125f}, {0.5f, 1.41421356f}, {200, kInf}, {-200, 0}}, 1e-6f);
    close_to("LOG_IEEE", op2::LOG_IEEE, {{1, 0}, {8, 3}, {0.25f, -2}, {0, -kInf}, {kInf, kInf}, {-1, kNan}}, 1e-6f);
    close_to("LOG_CLAMPED", op2::LOG_CLAMPED, {{1, 0}, {8, 3}, {0, -kMax}}, 1e-6f);
    close_to("RECIP_IEEE", op2::RECIP_IEEE, {{4, 0.25f}, {-0.5f, -2}, {0, kInf}, {-0.0f, -kInf}, {kInf, 0}}, 1e-6f);
    close_to("RECIP_CLAMPED", op2::RECIP_CLAMPED, {{4, 0.25f}, {0, kMax}, {-0.0f, -kMax}}, 1e-6f);
    close_to("RECIP_FF", op2::RECIP_FF, {{4, 0.25f}, {0, 0}, {-0.0f, 0}}, 1e-6f);
    close_to("RECIPSQRT_IEEE", op2::RECIPSQRT_IEEE, {{4, 0.5f}, {0.25f, 2}, {0, kInf}}, 1e-6f);
    close_to("RECIPSQRT_CLAMPED", op2::RECIPSQRT_CLAMPED, {{4, 0.5f}, {0, kMax}}, 1e-6f);
    close_to("RECIPSQRT_FF", op2::RECIPSQRT_FF, {{4, 0.5f}, {0, 0}}, 1e-6f);
    close_to("SQRT_IEEE", op2::SQRT_IEEE, {{4, 2}, {2, 1.41421356f}, {0, 0}}, 1e-6f);
    // Turns, not radians, and exact far from 0.
    close_to("SIN", op2::SIN, {{0, 0}, {0.25f, 1}, {0.5f, 0}, {-0.25f, -1}, {1.0f / 12, 0.5f}, {1000.25f, 1}, {-7.75f, 1}}, 1e-5f);
    close_to("COS", op2::COS, {{0, 1}, {0.25f, 0}, {0.5f, -1}, {1, 1}, {1.0f / 6, 0.5f}, {4096, 1}}, 1e-5f);
}

TEST_CASE(three_operands) {
    const std::vector<float> values = {0.0f, 1.0f, -2.0f, 0.5f, kInf, kNan, 1e-20f};
    const auto mul = [](float a, float b) { return a == 0 || b == 0 ? 0.0f : a * b; };
    const auto lit = [mul](float a, float b, float c) { return b > -std::numeric_limits<float>::max() && c > 0 ? mul(a, b) : -std::numeric_limits<float>::max(); };
    const struct { const char* name; uint32_t code; std::function<uint32_t(uint32_t, uint32_t, uint32_t)> fn; } kTests[] = {
        {"MULADD", op3::MULADD, [&](uint32_t a, uint32_t b, uint32_t c) { return bits(mul(number(a), number(b)) + number(c)); }},
        {"MULADD_M2", op3::MULADD_M2, [&](uint32_t a, uint32_t b, uint32_t c) { return bits((mul(number(a), number(b)) + number(c)) * 2); }},
        {"MULADD_M4", op3::MULADD_M4, [&](uint32_t a, uint32_t b, uint32_t c) { return bits((mul(number(a), number(b)) + number(c)) * 4); }},
        {"MULADD_D2", op3::MULADD_D2, [&](uint32_t a, uint32_t b, uint32_t c) { return bits((mul(number(a), number(b)) + number(c)) / 2); }},
        {"MULADD_IEEE_M2", op3::MULADD_IEEE_M2, [](uint32_t a, uint32_t b, uint32_t c) { return bits((number(a) * number(b) + number(c)) * 2); }},
        {"MULADD_IEEE_M4", op3::MULADD_IEEE_M4, [](uint32_t a, uint32_t b, uint32_t c) { return bits((number(a) * number(b) + number(c)) * 4); }},
        {"MUL_LIT_M2", op3::MUL_LIT_M2, [&](uint32_t a, uint32_t b, uint32_t c) { return bits(lit(number(a), number(b), number(c)) * 2); }},
        {"MUL_LIT_M4", op3::MUL_LIT_M4, [&](uint32_t a, uint32_t b, uint32_t c) { return bits(lit(number(a), number(b), number(c)) * 4); }},
        {"MULADD_IEEE", op3::MULADD_IEEE, [](uint32_t a, uint32_t b, uint32_t c) { return bits(number(a) * number(b) + number(c)); }},
        {"MULADD_IEEE_D2", op3::MULADD_IEEE_D2, [](uint32_t a, uint32_t b, uint32_t c) { return bits((number(a) * number(b) + number(c)) / 2); }},
        {"MUL_LIT", op3::MUL_LIT, [&](uint32_t a, uint32_t b, uint32_t c) { return bits(lit(number(a), number(b), number(c))); }},
        {"MUL_LIT_D2", op3::MUL_LIT_D2, [&](uint32_t a, uint32_t b, uint32_t c) { return bits(lit(number(a), number(b), number(c)) / 2); }},
        {"CNDE", op3::CNDE, [](uint32_t a, uint32_t b, uint32_t c) { return number(a) == 0 ? b : c; }},
        {"CNDGT", op3::CNDGT, [](uint32_t a, uint32_t b, uint32_t c) { return number(a) > 0 ? b : c; }},
        {"CNDGE", op3::CNDGE, [](uint32_t a, uint32_t b, uint32_t c) { return number(a) >= 0 ? b : c; }},
        {"CNDE_INT", op3::CNDE_INT, [](uint32_t a, uint32_t b, uint32_t c) { return a == 0 ? b : c; }},
        {"CNDGT_INT", op3::CNDGT_INT, [](uint32_t a, uint32_t b, uint32_t c) { return int32_t(a) > 0 ? b : c; }},
        {"CNDGE_INT", op3::CNDGE_INT, [](uint32_t a, uint32_t b, uint32_t c) { return int32_t(a) >= 0 ? b : c; }},
    };
    for (const auto& t : kTests) {
        Program p;
        p.alu({{op3i(t.code, x(1), r(0, 0), r(0, 1), r(0, 2))}});
        p.export_pixel(0, 1);
        Machine m(pixel_key(p));
        uint32_t wrong = 0;
        for (const float a : values) for (const float b : values) for (const float c : values) {
            m.call.inputs[0] = floats(a, b, c);
            if (!m.run()) return;
            const uint32_t e = t.fn(bits(a), bits(b), bits(c));
            if (!same(m.word(0, 0), e, true) && wrong++ < 4) std::printf("  %s(%g, %g, %g) = %08X, not %08X\n", t.name, a, b, c, m.word(0, 0), e);
        }
        CHECK_EQ(wrong, 0u);
    }
}

TEST_CASE(not_translated) {
    for (const uint32_t code : {op2::ADD_64, op2::MUL_64, op2::FREXP_64, op2::FLT32_TO_FLT64, op2::PRED_SETE_64}) {
        Program p;
        p.alu({{op(code, x(1), r(0, 0), r(0, 1))}});
        p.export_pixel(0, 1);
        refused(pixel_key(p), "64 bits");
    }
    Program p;
    p.alu({{op(op2::RECIP_INT, x(1), r(0, 0))}});
    refused(pixel_key(p), "RECIP_INT");
}

TEST_MAIN_BEGIN
    RUN(a_wrong_reference_is_noticed);
    RUN(sums_and_products);
    RUN(roundings);
    RUN(comparisons_of_floats);
    RUN(comparisons_of_integers);
    RUN(counters_of_predicates);
    RUN(whole_numbers);
    RUN(conversions);
    RUN(transcendental);
    RUN(three_operands);
    RUN(not_translated);
TEST_MAIN_END
