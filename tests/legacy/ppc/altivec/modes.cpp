// The two units of the Cell in turn: the vector unit rounds to the nearest and follows VSCR[NJ], the scalar one follows FPSCR and computes with denormal numbers. The
// functions are in make.cpp; f1 + f2 and v4 + v5 come out differently in each mode.
#include "altivec/harness.hpp"

namespace nue::legacy::ppc::test {
namespace {
constexpr uint64_t kOne = 0x3FF0000000000000ull, kAfterOne = kOne + 1;
const Bytes kA = words(0x00000001, 0x3F800000, 0xBF800000, 0x00800000), kB = words(0x00000001, 0x33C00000, 0xB3C00000, 0x80400000);
// 1 + 1.5 * 2^-24 goes up to the nearest, in either direction of zero; the first and the last word are denormal numbers and what they make.
const Bytes kKept = words(0x00000002, 0x3F800001, 0xBF800001, 0x00400000), kFlushed = words(0x00000000, 0x3F800001, 0xBF800001, 0x00800000);

void start(VectorGuest& g, uint32_t fpscr, uint32_t vscr) {
    Vectors s;
    s.v[4] = kA;
    s.v[5] = kB;
    s.fpscr = fpscr;
    s.vscr = vscr;
    put(g.ctx, s);
    g.ctx.f1.u64 = kOne;
    g.ctx.f2.u64 = 0x3CB8000000000000ull;                               // 1.5 * 2^-52: the sum lies half way between 1 + 2^-52 and 1 + 2^-51
}
uint64_t scalar_sum(uint32_t mode) { return mode == 0 || mode == 2 ? kOne + 2 : kAfterOne; }                  // to the even one, or up; down and to zero the one below
Bytes vector(const VectorGuest& g, int n) { return from_register(g.ctx.v[n]); }

void in_turn(VectorGuest& g) {
    for (uint32_t mode = 0; mode < 4; ++mode)
        for (const uint32_t nj : {kPpcNonJava, 0u}) {
            const Bytes sum = nj ? kFlushed : kKept;
            start(g, mode, nj);
            g.call("in_turn");
            CHECK(vector(g, 3) == sum && vector(g, 6) == sum);
            CHECK_EQ(g.ctx.f3.u64, scalar_sum(mode));
            CHECK_EQ(g.ctx.f4.u64, scalar_sum(mode));
            CHECK_EQ(ppc_read_fpscr(g.ctx), mode);

            start(g, mode, nj);
            g.call("vector_last");                                      // the host stays with the vector unit
            g.ctx.f1.u64 = 3;                                           // and the scalar one adds denormal doubles all the same
            g.ctx.f2.u64 = 4;
            g.call("scalar_only");
            CHECK_EQ(g.ctx.f3.u64, 7u);
        }
}
void fpscr_written_between(VectorGuest& g) {
    for (const uint32_t nj : {kPpcNonJava, 0u})
        for (uint32_t mode = 0; mode < 4; ++mode) {
            const Bytes sum = nj ? kFlushed : kKept;
            start(g, mode, nj);
            g.call("modes_in_a_row");
            CHECK(vector(g, 3) == sum && vector(g, 6) == sum && vector(g, 7) == sum);
            CHECK_EQ(g.ctx.f3.u64, scalar_sum(2));
            CHECK_EQ(g.ctx.f4.u64, scalar_sum(3));
            CHECK_EQ(ppc_read_fpscr(g.ctx), 0u);

            start(g, mode, nj);
            g.call("across_a_call");                                    // the other function writes FPSCR and computes with vectors
            CHECK(vector(g, 3) == sum && vector(g, 6) == sum && vector(g, 7) == sum);
            CHECK_EQ(g.ctx.f3.u64, scalar_sum(2));
            CHECK_EQ(ppc_read_fpscr(g.ctx), 2u);
        }
}
void vscr_written_between(VectorGuest& g) {
    for (uint32_t mode = 0; mode < 4; ++mode)
        for (const uint32_t before : {0u, 0x10000u, 1u, 0x10001u}) {
            start(g, mode, before);
            g.ctx.v10 = to_register(words(~0u, ~0u, ~0u, 0xFFFFFFFFu)); // only NJ and SAT are there
            g.ctx.v11 = to_register(words(~0u, ~0u, ~0u, 0xFFFEFFFEu));
            g.call("vscr_on_off");
            CHECK(vector(g, 3) == kFlushed && vector(g, 6) == kKept);
            CHECK(vector(g, 7) == words(0, 0, 0, 0) && vector(g, 8) == words(0, 0, 0, 0x10001));
            CHECK_EQ(g.ctx.f3.u64, scalar_sum(mode));
            CHECK_EQ(g.ctx.vscr, 0u);
        }
}
void sat_is_seen(VectorGuest& g) {                                      // it stays until mtvscr
    Vectors s;
    s.v[4] = words(0x7F000000, 0, 0, 0);
    s.v[5] = words(0x01000000, 0, 0, 0);
    put(g.ctx, s);
    g.call("sat");
    CHECK(vector(g, 6) == words(0, 0, 0, 0) && vector(g, 7) == words(0, 0, 0, 1) && vector(g, 8) == words(0, 0, 0, 1) && vector(g, 9) == words(0, 0, 0, 0));
}
}  // namespace

void the_two_units() {
    VectorGuest& g = guest();
    sat_is_seen(g);
    if (kRules.modes) {                                                 // not with skip_flush_mode
        in_turn(g);
        fpscr_written_between(g);
        vscr_written_between(g);
    }
    ppc_write_fpscr(g.ctx, 0, ~0u);
}

}  // namespace nue::legacy::ppc::test
