// Short vectors: which registers an operation goes over with LEN and STRIDE. The lists are those of the processor's manual (DDI 0274G, examples 2-1 to 2-4, which DDI 0360F repeats) and
// worked out by hand; then every length, stride and place of the operands against a loop that is written as those lists are read.
#include "a32/vfp/inputs.hpp"
#include "nue_legacy/arm/a32/vfp.h"
#include "nue_test.h"

#include <cstring>
#include <initializer_list>

using namespace nue::legacy::arm;
using namespace vfp_test;

namespace {

constexpr uint32_t len(uint32_t registers, uint32_t stride = 1) { return kFlush | kDefaultNan | (registers - 1) << 16 | (stride == 2 ? 3u << 20 : 0); }

struct File {                                                               // each register holds another number, and sums tell which two were added
    float s[32];
    File() { for (int k = 0; k < 32; ++k) s[k] = float(k + 1) + (k + 1) / 64.0f; }
};
bool same(const float* got, const float* wanted) {
    bool good = true;
    for (int k = 0; k < 32; ++k) if (std::memcmp(got + k, wanted + k, 4)) { std::printf("  s%d is %g, and not %g\n", k, double(got[k]), double(wanted[k])); good = false; }
    return good;
}
struct Step { int d, n, m; };
bool adds(uint32_t fpscr, Step first, std::initializer_list<Step> steps) {
    File got, wanted;
    uint32_t status = fpscr;
    a32_vfp_vector<A32Vfp::Add>(got.s, uint32_t(first.d), uint32_t(first.n), uint32_t(first.m), status);
    for (const Step& k : steps) wanted.s[k.d] = wanted.s[k.n] + wanted.s[k.m];
    return same(got.s, wanted.s) && status == fpscr;
}

}  // namespace

TEST_CASE(lists) {
    CHECK(adds(len(6), {11, 22, 31}, {{11, 22, 31}, {12, 23, 24}, {13, 16, 25}, {14, 17, 26}, {15, 18, 27}, {8, 19, 28}}));                  // example 2-1: all three wrap
    CHECK(adds(len(4), {16, 0, 8}, {{16, 0, 8}, {17, 1, 9}, {18, 2, 10}, {19, 3, 11}}));                                                      // 2-2: n steps in the first bank too
    CHECK(adds(len(4), {8, 16, 3}, {{8, 16, 3}, {9, 17, 3}, {10, 18, 3}, {11, 19, 3}}));                                                      // m in the first bank stays
    CHECK(adds(len(4), {8, 6, 24}, {{8, 6, 24}, {9, 7, 25}, {10, 0, 26}, {11, 1, 27}}));                                                      // n goes round there
    CHECK(adds(len(4, 2), {8, 16, 24}, {{8, 16, 24}, {10, 18, 26}, {12, 20, 28}, {14, 22, 30}}));                                             // STRIDE 2
    CHECK(adds(len(4, 2), {13, 17, 30}, {{13, 17, 30}, {15, 19, 24}, {9, 21, 26}, {11, 23, 28}}));                                            // and round the end of a bank
    CHECK(adds(len(3, 2), {31, 23, 7}, {{31, 23, 7}, {25, 17, 7}, {27, 19, 7}}));
    CHECK(adds(len(8), {28, 8, 16}, {{28, 8, 16}, {29, 9, 17}, {30, 10, 18}, {31, 11, 19}, {24, 12, 20}, {25, 13, 21}, {26, 14, 22}, {27, 15, 23}}));
    CHECK(adds(len(4), {8, 8, 8}, {{8, 8, 8}, {9, 9, 9}, {10, 10, 10}, {11, 11, 11}}));                                                       // onto itself
}
TEST_CASE(doubles) {
    double got[16], wanted[16];
    const auto fresh = [&] { for (int k = 0; k < 16; ++k) got[k] = wanted[k] = k + 1 + (k + 1) / 64.0; };
    uint32_t fpscr = len(2);
    fresh();
    a32_vfp_vector<A32Vfp::Mul>(got, 12, 8, 2, fpscr);                      // example 2-3: a scalar in the first bank
    wanted[12] = wanted[8] * wanted[2];
    wanted[13] = wanted[9] * wanted[2];
    CHECK(!std::memcmp(got, wanted, sizeof got));
    fresh();
    fpscr = len(4);
    a32_vfp_vector<A32Vfp::Sub>(got, 6, 11, 13, fpscr);                     // banks of four: all three go round
    for (const Step& k : {Step{6, 11, 13}, Step{7, 8, 14}, Step{4, 9, 15}, Step{5, 10, 12}}) wanted[k.d] = wanted[k.n] - wanted[k.m];
    CHECK(!std::memcmp(got, wanted, sizeof got));
    fresh();
    fpscr = len(2, 2);
    a32_vfp_vector<A32Vfp::Neg>(got, 7, 7, 14, fpscr);
    wanted[7] = -wanted[14];
    wanted[5] = -wanted[12];
    CHECK(!std::memcmp(got, wanted, sizeof got));
}
// Every operation over a vector is that operation over one register after the other.
template <A32Vfp op> static bool each(const char* name) {
    int bad = 0;
    Random random(uint64_t(op) + 1);
    for (int k = 0; k < 4000; ++k) {
        const uint32_t length = 1 + random.below(8), stride = 1 + random.below(2), d = 8 + random.below(24), n = random.below(32), m = random.below(32), before = len(length, stride);
        float got[32], wanted[32];
        for (int j = 0; j < 32; ++j) got[j] = wanted[j] = float(1 + random.below(1000)) / 8;
        uint32_t fpscr = before, status = before;
        a32_vfp_vector<op>(got, d, n, m, fpscr);
        for (uint32_t j = 0; j < length; ++j) {
            const auto place = [&](uint32_t first) { return first / 8 * 8 + (first % 8 + j * stride) % 8; };
            const uint32_t from = m < 8 ? m : place(m);
            wanted[place(d)] = a32_vfp<op>(wanted[place(d)], wanted[place(n)], wanted[from], status);
        }
        bad += std::memcmp(got, wanted, sizeof got) != 0 || fpscr != status;
    }
    if (bad) std::printf("  %s: %d of 4000\n", name, bad);
    return !bad;
}
TEST_CASE(every_operation) {
    CHECK(each<A32Vfp::Mla>("vmla"));
    CHECK(each<A32Vfp::Mls>("vmls"));
    CHECK(each<A32Vfp::Nmla>("vnmla"));
    CHECK(each<A32Vfp::Nmls>("vnmls"));
    CHECK(each<A32Vfp::Mul>("vmul"));
    CHECK(each<A32Vfp::Nmul>("vnmul"));
    CHECK(each<A32Vfp::Add>("vadd"));
    CHECK(each<A32Vfp::Sub>("vsub"));
    CHECK(each<A32Vfp::Div>("vdiv"));
    CHECK(each<A32Vfp::Mov>("vmov"));
    CHECK(each<A32Vfp::Abs>("vabs"));
    CHECK(each<A32Vfp::Neg>("vneg"));
    CHECK(each<A32Vfp::Sqrt>("vsqrt"));
}
TEST_CASE(which_operation) {                                                // a32_vfp picks the function: one case each whose answers all differ
    uint32_t f = 0;
    CHECK_EQ(a32_vfp<A32Vfp::Mla>(100.0f, 6.0f, 4.0f, f), 124.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Mls>(100.0f, 6.0f, 4.0f, f), 76.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Nmla>(100.0f, 6.0f, 4.0f, f), -124.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Nmls>(100.0f, 6.0f, 4.0f, f), -76.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Mul>(100.0f, 6.0f, 4.0f, f), 24.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Nmul>(100.0f, 6.0f, 4.0f, f), -24.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Add>(100.0f, 6.0f, 4.0f, f), 10.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Sub>(100.0f, 6.0f, 4.0f, f), 2.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Div>(100.0f, 6.0f, 4.0f, f), 1.5f);
    CHECK_EQ(a32_vfp<A32Vfp::Mov>(100.0f, 6.0f, -4.0f, f), -4.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Abs>(100.0f, 6.0f, -4.0f, f), 4.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Neg>(100.0f, 6.0f, 4.0f, f), -4.0f);
    CHECK_EQ(a32_vfp<A32Vfp::Sqrt>(100.0f, 6.0f, 4.0f, f), 2.0f);
    CHECK_EQ(f, 0u);
}

TEST_MAIN_BEGIN
RUN(lists);
RUN(doubles);
RUN(every_operation);
RUN(which_operation);
TEST_MAIN_END
