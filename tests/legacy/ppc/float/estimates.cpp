// The functions behind fres and frsqrte. For the 750 family every piece of both tables, at every step, against Andrew Church's steps (church.hpp), at the exponents where
// something changes; for all of them how good the estimates are, which the architecture and the handbooks of the processors promise.
#include "float/church.hpp"
#include "nue_legacy/ppc/float.h"
#include "nue_test.h"

#include <algorithm>
#include <cmath>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
TEST_CASE(fres_750) {
    int wrong = 0, tried = 0;
    for (const uint32_t e : {0u, 1u, 2u, 100u, 126u, 127u, 128u, 252u, 253u, 254u, 255u})
        for (uint32_t step = 0; step < 0x8000; ++step)
            for (const uint32_t rest : {0u, 1u, 0xFFu}) {
                const uint32_t w = (step & 1 ? 0x80000000u : 0) | e << 23 | step << 8 | rest;
                ++tried;
                if (ppc_to_single(ppc_fres_750(ppc_from_single(w))) == church_fres(w)) continue;
                if (++wrong < 20) std::printf("  fres(%08x) is %08x, not %08x\n", w, ppc_to_single(ppc_fres_750(ppc_from_single(w))), church_fres(w));
            }
    CHECK_EQ(wrong, 0);
    CHECK_EQ(tried, 11 * 0x8000 * 3);
    CHECK_EQ(ppc_bits(ppc_fres_750(ppc_double(1))), 0x47EFFFFFE0000000ull);                                  // beyond the singles on both sides
    CHECK_EQ(ppc_bits(ppc_fres_750(ppc_double(0xC7F0000000000000ull))), kSign);
    CHECK_EQ(ppc_bits(ppc_fres_750(ppc_double(0x7FF4000000000001ull))), 0x7FFC000000000001ull);
}
TEST_CASE(frsqrte_750) {
    int wrong = 0;
    for (const uint64_t e : {0ull, 1ull, 2ull, 1022ull, 1023ull, 1024ull, 2045ull, 2046ull, 2047ull, 2048ull + 1023ull})
        for (uint64_t step = 0; step < 0x8000; ++step)
            for (const uint64_t rest : {0ull, 1ull, 0x1FFFFFFFFFull}) {
                const uint64_t d = e << 52 | step << 37 | rest;
                if (ppc_bits(ppc_frsqrte_750(ppc_double(d))) == church_frsqrte(d)) continue;
                if (++wrong < 20) std::printf("  frsqrte(%016llx) is %016llx, not %016llx\n", (unsigned long long)d, (unsigned long long)ppc_bits(ppc_frsqrte_750(ppc_double(d))), (unsigned long long)church_frsqrte(d));
            }
    for (int low = 0; low < 52; ++low) wrong += ppc_bits(ppc_frsqrte_750(ppc_double(1ull << low))) != church_frsqrte(1ull << low);         // every length of a denormal number
    CHECK_EQ(wrong, 0);
}

template <class F> double worst(F f) {
    double most = 0;
    for (uint64_t e = 1000; e < 1050; ++e)
        for (uint64_t step = 0; step < 0x1000; ++step) {
            const double x = ppc_double(e << 52 | step << 40 | 0xFFFFFFFFFFull * (step & 1));
            most = std::max(most, std::fabs(f(x)));
        }
    return most;
}
TEST_CASE(how_good) {
    CHECK(worst([](double x) { return ppc_fres_750(x) * x - 1; }) <= 1.0 / 4096);
    CHECK(worst([](double x) { return ppc_frsqrte_750(x) * std::sqrt(x) - 1; }) <= 1.0 / 4096);
    CHECK(worst([](double x) { return ppc_fres_cell(x) * x - 1; }) <= 1.0 / 256 + 1e-12);
    CHECK(worst([](double x) { return ppc_frsqrte_cell(x) * std::sqrt(x) - 1; }) <= 1.0 / 32 + 1e-12);
}
TEST_CASE(cell_falls_everywhere) {                                      // a wrong number among the 128 would stick out
    for (uint32_t k = 1; k < 128; ++k) CHECK(kPpcFresCell[k] < kPpcFresCell[k - 1] && kPpcFresCell[k - 1] - kPpcFresCell[k] <= 0x40);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(fres_750);
RUN(frsqrte_750);
RUN(how_good);
RUN(cell_falls_everywhere);
TEST_MAIN_END
