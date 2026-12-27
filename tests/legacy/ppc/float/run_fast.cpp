// The options that leave the console's results for the host's speed: what they give is what the README says they give, and nothing worse.
#include "float/operands.hpp"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
using tool::Op;
uint32_t function_of(uint32_t word) {
    const Guest& g = guest();
    for (size_t n = 0; n < g.list.words.size(); ++n) if (g.list.words[n] == word) return float_function(n);
    CHECK(false);
    return 0;
}
double number(uint64_t d) { return ppc_double(d); }

TEST_CASE(two_roundings) {
    Guest& g = guest();
    const uint32_t madds = function_of(tool::encode(Op::fmadds, {3, 4, 5, 6})), nmsub = function_of(tool::encode(Op::fnmsub, {3, 4, 5, 6}));
    int fused = 0;
    for (int k = 0; k < 4000; ++k) {
        const uint64_t a = some_single(), c = some_single() | (noise() & 0x1FFFFFFF), b = ppc_bits(-number(a) * number(c) * (k & 1 ? 1 : 0.5));
        g.ctx.f4.u64 = a;
        g.ctx.f5.u64 = c;
        g.ctx.f6.u64 = b;
        const double product = number(a) * number(c);
        g.call(madds);
        CHECK_EQ(g.ctx.f3.u64, ppc_bits(double(float(product + number(b)))));
        fused += number(g.ctx.f3.u64) != double(float(std::fma(number(a), number(c), number(b))));
        g.call(nmsub);
        CHECK_EQ(g.ctx.f3.u64, ppc_bits(-(product - number(b))));
    }
    CHECK(fused > 1000);                                                // where a sum cancels, what was rounded away is all there is
}

TEST_CASE(divided_estimates) {
    Guest& g = guest();
    for (int k = 0; k < 1000; ++k) {
        const uint64_t x = some_double() & ~kSign;
        if (is_nan(x)) continue;
        g.ctx.f1.u64 = x;
        g.call(g.at("fres"));
        CHECK_EQ(g.ctx.f3.u64, ppc_bits(double(float(1.0 / number(x)))));
        g.call(g.at("frsqrte"));
        CHECK_EQ(g.ctx.f3.u64, ppc_bits(1.0 / std::sqrt(number(x))));
    }
}

TEST_CASE(mode_stays) {
    Guest& g = guest();
    if (!kCell) return;
    g.ctx.fpscr.enableFlushMode();
    g.ctx.f4.u64 = 1;
    g.ctx.f5.u64 = 2;
    g.call(function_of(tool::encode(Op::fadd, {3, 4, 5})));
    CHECK_EQ(g.ctx.f3.u64, 0u);                                         // both denormal, in the vector unit's mode
    CHECK((PPCFPSCRRegister::getcsr() & PPCFPSCRRegister::kFlushMask) != 0);
    g.ctx.fpscr.disableFlushMode();
}
}  // namespace

int main(int argc, char** argv) {
    if (!guest().open(argc, argv)) return 1;
    RUN(two_roundings);
    RUN(divided_estimates);
    RUN(mode_stays);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
