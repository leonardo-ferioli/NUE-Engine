// The four vector estimates: against results recorded on hardware, against the bounds of the architecture and of a Cell, and the vector form against the scalar one, in
// every place of a register.
#include "altivec/recorded_estimates.hpp"
#include "nue_legacy/ppc/altivec/estimates.h"
#include "nue_test.h"

#include <cstdio>
#include <iterator>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
using Estimate = PPCVec (*)(uint32_t, PPCVec);
using Scalar = uint32_t (*)(uint32_t, bool);

float single(uint32_t w) { float f; std::memcpy(&f, &w, sizeof f); return f; }
uint32_t bits(float f) { uint32_t w; std::memcpy(&w, &f, sizeof w); return w; }
uint32_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return uint32_t(s >> 20); }

template <size_t N> void recorded(const char* name, Estimate estimate, const Recorded (&list)[N], uint32_t vscr) {
    int wrong = 0;
    for (size_t k = 0; k < N; ++k)
        for (int place = 0; place < 4; ++place) {                       // with the neighbours of the list, and with ordinary numbers, for which the short way is taken
            PPCLanesU32 among = {list[(k + 1) % N].in, list[(k + 2) % N].in, list[(k + 3) % N].in, list[(k + 4) % N].in}, plain = PPCLanesU32{} + bits(1.5f);
            among[place] = plain[place] = list[k].in;
            for (const PPCLanesU32& in : {among, plain}) {
                const PPCLanesU32 out = estimate(vscr, in).u32();
                ++nue_test::checks();
                if (out[place] == list[k].out) continue;
                if (++wrong < 5) std::printf("  FAIL %s of %08x is %08x, not %08x\n", name, unsigned(list[k].in), unsigned(out[place]), unsigned(list[k].out));
                ++nue_test::failures();
            }
        }
}
TEST_CASE(recorded_results) {
    recorded("vrefp", &ppc_vrefp, kRecordedVrefp, kPpcNonJava);
    recorded("vrsqrtefp", &ppc_vrsqrtefp, kRecordedVrsqrtefp, kPpcNonJava);
    recorded("vlogefp", &ppc_vlogefp, kRecordedVlogefp, kPpcNonJava);
    recorded("vexptefp", &ppc_vexptefp, kRecordedVexptefp, kPpcNonJava);
    recorded("vrefp", &ppc_vrefp, kRecordedVrefpKept, 0);
    recorded("vrsqrtefp", &ppc_vrsqrtefp, kRecordedVrsqrtefpKept, 0);
    recorded("vlogefp", &ppc_vlogefp, kRecordedVlogefpKept, 0);
}

TEST_CASE(lanes_and_scalars) {
    const struct { const char* name; Estimate vector; Scalar scalar; } all[] = {
        {"vrefp", &ppc_vrefp, &ppc_vrefp_of}, {"vrsqrtefp", &ppc_vrsqrtefp, &ppc_vrsqrtefp_of}, {"vlogefp", &ppc_vlogefp, &ppc_vlogefp_of}, {"vexptefp", &ppc_vexptefp, &ppc_vexptefp_of}};
    for (const auto& e : all) {
        int wrong = 0;
        for (int k = 0; k < 400000 && wrong == 0; ++k) {
            PPCLanesU32 in = {noise(), noise(), noise(), noise()};
            if (k % 4) in = (in & (k % 4 == 1 ? 0x007FFFFFu : 0x807FFFFFu)) | (PPCLanesU32{noise(), noise(), noise(), noise()} % 24 + (k % 4 == 3 ? 110u : 118u)) << 23;     // all four ordinary
            const uint32_t vscr = k & 8 ? kPpcNonJava : 0;
            const PPCLanesU32 out = e.vector(vscr, in).u32();
            for (int n = 0; n < 4; ++n) wrong += out[n] != e.scalar(in[n], vscr != 0);
        }
        CHECK_EQ(wrong, 0);
        if (wrong) std::printf("  %s\n", e.name);
    }
}

// The architecture: 1 / x and 1 / sqrt(x) within 1 / 4096 of the value, 2^x within 1 / 16, the logarithm within 1 / 32 (and nearer 1, a fraction of it).
TEST_CASE(good_enough) {
    double worst[4] = {};
    const auto keep = [&](int n, double error) { if (std::fabs(error) > worst[n]) worst[n] = std::fabs(error); };
    for (uint32_t w = 0x3F000000u; w < 0x40800000u; w += 37) {          // two even and two odd exponents, every piece of every table
        const PPCVec in = PPCLanesU32{} + w;
        const double x = single(w);
        keep(0, double(single(ppc_vrefp(0, in).u32()[0])) * x - 1);
        keep(1, double(single(ppc_vrsqrtefp(0, in).u32()[1])) * std::sqrt(x) - 1);
        keep(2, double(single(ppc_vlogefp(0, in).u32()[2])) - std::log2(x));
        keep(3, double(single(ppc_vexptefp(0, in).u32()[3])) / std::exp2(x) - 1);
        keep(3, double(single(ppc_vexptefp(0, PPCLanesU32{} + (w | 0x80000000u)).u32()[3])) / std::exp2(-x) - 1);
    }
    std::printf("  the largest errors: 1/x %.2g, 1/sqrt(x) %.2g, log2(x) %.2g, 2^x %.2g\n", worst[0], worst[1], worst[2], worst[3]);
    CHECK(worst[0] <= 1.0 / 4096 && worst[1] <= 1.0 / 4096 && worst[2] <= 1.0 / 32 && worst[3] <= 1.0 / 16);
    CHECK(worst[0] > 0 && worst[1] > 0 && worst[2] > 0 && worst[3] > 0);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(recorded_results);
RUN(lanes_and_scalars);
RUN(good_enough);
TEST_MAIN_END
