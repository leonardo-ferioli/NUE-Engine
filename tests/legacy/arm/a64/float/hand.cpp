// The functions of guest.cpp that are written by hand, against the same in C++.
#include "a64/float/run.hpp"
#include "a64/float/guest.hpp"

#include <bit>
#include <cmath>
#include <limits>
#include <utility>

using namespace nue::legacy::arm;

namespace float_test {
namespace {

constexpr float kNanF = std::numeric_limits<float>::quiet_NaN(), kInfF = std::numeric_limits<float>::infinity();
constexpr double kNan = std::numeric_limits<double>::quiet_NaN(), kInf = std::numeric_limits<double>::infinity();
template <class F> uint64_t bits(F v) { if constexpr (sizeof(F) == 4) return std::bit_cast<uint32_t>(v); else return std::bit_cast<uint64_t>(v); }

void numbers(Guest& g) {
    Random r(3);
    const auto single = [&] { return float(int32_t(r())) * 0x1p-20f; };
    for (int k = 0; k < 2000; ++k) {
        const float a = single(), b = single(), x = single(), y = single(), t = float(r.below(1025)) / 1024;
        const float dx = a - x, dy = b - y;
        CHECK_EQ(bits(g.call<float>("distance", a, b, x, y)), bits(std::sqrt(std::fma(dy, dy, dx * dx))));
        CHECK_EQ(bits(g.call<float>("lerp", a, b, t)), bits(std::fma(b - a, t, a)));
        CHECK_EQ(bits(g.call<double>("lerp_double", double(a), double(b), double(t) / 3)), bits(std::fma(double(b) - double(a), double(t) / 3, double(a))));
        const int32_t whole = int32_t(r.below(20001)) - 10000;
        CHECK_EQ(g.call<int32_t>("scaled", whole, t), int32_t(float(whole) * t));
        const double v = double(a) / 2048, q = v * v;
        double p = std::fma(kSine[5], q, kSine[4]);
        for (int n = 3; n >= 0; --n) p = std::fma(p, q, kSine[n]);
        const double sine = g.call<double>("sine", v);
        CHECK_EQ(bits(sine), bits(std::fma(p * q, v, v)));
        CHECK_NEAR(sine, std::sin(v), 1e-11);
    }
    CHECK_EQ(g.call<float>("distance", 0.0f, 0.0f, 3.0f, 4.0f), 5.0f);
    CHECK_EQ(g.call<int32_t>("scaled", 1000000, 1e9f), std::numeric_limits<int32_t>::max());            // too large, too small, none
    CHECK_EQ(g.call<int32_t>("scaled", -1000000, 1e9f), std::numeric_limits<int32_t>::min());
    CHECK_EQ(g.call<int32_t>("scaled", 1, kNanF), 0);
    std::vector<float> list(1000);
    float sum = 0;
    for (float& v : list) v = single(), sum += v;
    CHECK_EQ(bits(g.call<float>("average", list.data(), uint64_t(1000))), bits(sum / 1000));
    CHECK_EQ(g.call<float>("average", list.data(), uint64_t(0)), 0.0f);
}

void comparisons(Guest& g) {
    CHECK_EQ(g.call<int32_t>("classify", 0.5, 1.0, 2.0), 0);
    CHECK_EQ(g.call<int32_t>("classify", 1.0, 1.0, 2.0), 1);
    CHECK_EQ(g.call<int32_t>("classify", 2.0, 1.0, 2.0), 1);
    CHECK_EQ(g.call<int32_t>("classify", 2.5, 1.0, 2.0), 2);
    CHECK_EQ(g.call<int32_t>("classify", kNan, 1.0, 2.0), 3);
    CHECK_EQ(g.call<int32_t>("classify", 0.5, kNan, 2.0), 1);                                           // no order with NaN: neither below nor above
    CHECK_EQ(g.call<int32_t>("classify", 2.5, 1.0, kNan), 1);
    CHECK_EQ(g.call<int32_t>("classify", -kInf, 1.0, 2.0), 0);
    CHECK_EQ(g.call<int32_t>("classify", kInf, 1.0, kInf), 1);
    const float values[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-45f, -1e-45f, 3e38f, kInfF, -kInfF, kNanF};
    for (const uint64_t fpcr : {uint64_t(0), exact::kFlush}) for (const float a : values) for (const float b : values) {
        uint32_t status = 0;
        const uint32_t flags = exact::compare(uint32_t(bits(a)), uint32_t(bits(b)), false, fpcr, status);
        uint64_t wanted = 0;
        for (uint32_t cond = 0; cond < 14; ++cond) wanted |= holds(cond, flags) ? uint64_t(0x10001) << cond : 0;
        a64_set_fpcr(g.c, fpcr);
        const uint64_t got = g.call<uint64_t>("conditions", a, b);
        a64_set_fpcr(g.c, 0);
        CHECK_EQ(got, wanted);
        // A choice hands on what it chose, however small.
        a64_set_fpcr(g.c, fpcr);
        g.c.v[0] = bits(a) | 0x100000000;                                                               // two small doubles, the first one smaller
        g.c.v[1] = bits(b) | 0x200000000;
        a64_enter(g.c, g.at("smaller"));
        const uint64_t smaller = uint64_t(g.c.v[0]);
        a64_set_fpcr(g.c, 0);
        CHECK_EQ(smaller, fpcr ? bits(b) | 0x200000000 : bits(a) | 0x100000000);
    }
}

void modes(Guest& g) {
    // Two equal divisions with a change of FPCR between them are two divisions, whether their operands come from outside or are numbers of the function.
    for (const uint64_t outside : float_test::modes(false)) for (const uint64_t inside : float_test::modes(false)) {
        uint32_t status = 0;
        const auto quotient = [&](double a, double b, uint64_t fpcr) { return exact::div(bits(a), bits(b), fpcr, status); };
        for (const auto [a, b] : {std::pair{1.0, 3.0}, std::pair{-2.0, 7.0}, std::pair{1e-300, 1e20}, std::pair{0.0, -0.0}, std::pair{0x1p-1070, 0x1p-1070}}) {
            a64_set_fpcr(g.c, outside);
            g.call<double>("modes", a, b, inside);
            const uint64_t got[3] = {uint64_t(g.c.v[0]), uint64_t(g.c.v[1]), uint64_t(g.c.v[2])}, after = g.c.fpcr;
            a64_set_fpcr(g.c, 0);
            CHECK_EQ(got[0], quotient(a, b, outside));
            CHECK_EQ(got[1], quotient(a, b, inside));
            CHECK_EQ(got[2], quotient(a, b, outside));
            CHECK_EQ(after, outside);
        }
        a64_set_fpcr(g.c, outside);
        g.call<double>("third", inside);
        const uint64_t got[2] = {uint64_t(g.c.v[0]), uint64_t(g.c.v[1])};
        a64_set_fpcr(g.c, 0);
        CHECK_EQ(got[0], quotient(1, 3, outside));
        CHECK_EQ(got[1], quotient(1, 3, inside));
    }
}

// Many times around a loop whose number stops moving soon, so that the model knows the end of it. The time that ctest shows for one of these is what the operations cost in that
// mode (FLOAT.md): four for each time around, one in the fused loop.
uint64_t still(uint64_t v, uint64_t fpcr, bool fused) {
    uint32_t status = 0;
    for (int k = 0; k < 10000; ++k) {
        const uint64_t next = fused ? exact::madd(v, bits(0.7), bits(1.1), fpcr, status)
                                    : exact::mul(exact::sub(exact::div(exact::add(v, bits(1.1), fpcr, status), bits(3.0), fpcr, status), bits(0.1), fpcr, status), bits(0.9), fpcr, status);
        if (next == v) return v;
        v = next;
    }
    return 0;
}

}  // namespace

void long_loop(const std::filesystem::path& folder, const std::string& name) {
    static Guest g(folder);
    const bool fused = name == "cost_fused";
    const uint64_t fpcr = name == "cost_flushing" ? exact::kFlush : name == "cost_directed" ? kUp : 0, times = A64_FLOAT_STATUS || name == "cost_directed" ? 5000000 : 50000000;
    a64_set_fpcr(g.c, fpcr);
    const double end = fused ? g.call<double>("fused_series", 0.5, 0.7, 1.1, times) : g.call<double>("series", 0.5, 1.1, 3.0, 0.1, 0.9, times);
    a64_set_fpcr(g.c, 0);
    CHECK_EQ(bits(end), still(bits(0.5), fpcr, fused));
    CHECK(end != 0);
}

void hand_written(const std::filesystem::path& folder) {
    static Guest g(folder);
    numbers(g);
    comparisons(g);
    modes(g);
}

}  // namespace float_test
