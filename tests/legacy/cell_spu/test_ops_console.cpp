// Rows of cflts and cfltu that ps3recomp measured on a PlayStation 3 (CECHC04, firmware 4.81), with scales that no assembler writes: third_party/ps3recomp.
//
// Rows of kind M follow a rule, and so must the fast form, the exact one and the reference. Rows of kind U do not, and nobody knows the rule: there spu_conversion_unknown() must
// say so, and only there.
#include "nue_test.h"
#include "reference_cases.hpp"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
enum Kind { M, U };
struct Row { isa::Op op; int32_t i8; uint32_t x, console; Kind kind; };
const Row kRows[] = {
#define V(op, i8, x, console, kind) {isa::Op::op, i8, x, console, kind},
#include "third_party/ps3recomp/spu_cfl_console_lanes.inc"
#undef V
};
}  // namespace

TEST_CASE(measured_conversions) {
    const std::vector<Case> exact = exact_cases();
    int modelled = 0, unknown = 0;
    const uint32_t before = spu_host_mode_enter();
    for (const Row& row : kRows) {
        const bool to_unsigned = row.op == isa::Op::cfltu;
        for (int lane = 0; lane < 4; ++lane) {
            SPURegister a{}, fpscr{};
            a.u32[lane] = row.x;                                        // the other lanes are 0, and 0 has a rule of its own
            CHECK_EQ(spu_conversion_unknown(a, row.i8, to_unsigned), row.kind == U);
            if (row.kind == U) continue;
            SPURegister r{};
            case_of(row.op).run(r, fpscr, a, a, a, row.i8);
            CHECK_EQ(r.u32[lane], row.console);
            for (const Case& c : exact) if (c.op == row.op) { c.run(r, fpscr, a, a, a, row.i8); CHECK_EQ(r.u32[lane], row.console); }
            Quad want, f;
            case_of(row.op).want(want, f, reference::quad(a), {}, {}, row.i8);
            CHECK_EQ(reference::reg(want).u32[lane], row.console);
        }
        ++(row.kind == U ? unknown : modelled);
    }
    spu_host_mode_leave(before);
    std::printf("  %d rows that follow the rule, %d that do not\n", modelled, unknown);
    CHECK_EQ(modelled + unknown, 88);
}

TEST_CASE(no_assembler_writes_the_unknown_ones) {
    Random random(3);
    for (int32_t scale = 0; scale <= 127; ++scale) for (int k = 0; k < 200; ++k) {
        const SPURegister a = random.register_of(true, false);
        CHECK(!spu_conversion_unknown(a, 173 - scale, false) && !spu_conversion_unknown(a, 173 - scale, true));
    }
}

TEST_MAIN_BEGIN
RUN(measured_conversions);
RUN(no_assembler_writes_the_unknown_ones);
TEST_MAIN_END
