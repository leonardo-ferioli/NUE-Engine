// What the emitter writes for each instruction of the FPU, by what is known of the mode. That it does the right thing when it runs is in test_fpu.cpp.
#include "asm/assembler.hpp"
#include "emit/groups.hpp"
#include "nue_test.h"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::recomp;

namespace {

constexpr uint32_t kBase = 0x8C010000u;

struct Bench {
    Program program;
    Config config;
    Analysis analysis;
    Problems problems;

    Bench() {
        test::Assembler a(kBase, Profile::sh4);
        a.rts(); a.nop();
        program = a.program("one");
        GuestFunction f;
        f.address = kBase;
        f.blocks = {{kBase, kBase + 4}};
        analysis.functions.push_back(f);
    }
    // The text of one instruction; empty when neither group knows it.
    std::string text(Op op, unsigned n, unsigned m, FpuModes modes = {}, bool inner = false) {
        const Instruction i = isa::decode(kBase, isa::encode(op, n, m), Profile::sh4);
        analysis.functions[0].modes = {{kBase, modes}};
        analysis.functions[0].inner = inner;
        std::string out;
        Unit unit(program, config, analysis, 0, out, problems);
        const bool one = emit_fpu(unit, i);
        CHECK(one || out.empty());
        if (!one && !emit_vector(unit, i)) { CHECK(out.empty()); return ""; }
        CHECK(out.size() > 5 && out.substr(0, 4) == "    " && out.back() == '\n');
        return out.substr(4, out.size() - 5);
    }
};

void same(const std::string& got, const std::string& expected, int line) {
    ++nue_test::checks();
    if (got == expected) return;
    ++nue_test::failures();
    std::printf("  FAIL tool_modes_emit.cpp:%d\n    %s\n    %s\n", line, got.c_str(), expected.c_str());
}
#define SAME(got, expected) same(got, expected, __LINE__)

constexpr FpuModes kSingles = {Mode::clear, Mode::unknown}, kDoubles = {Mode::set, Mode::unknown}, kOnes = {Mode::unknown, Mode::clear}, kPairs = {Mode::unknown, Mode::set};

}  // namespace

TEST_CASE(no_row_is_left_out) {
    Bench b;
    unsigned rows = 0;
    for (unsigned o = 1; o < unsigned(Op::count); ++o) {
        const Op op = Op(o);
        const bool fpu = (isa::row(op).flags & isa::kFpu) != 0;
        rows += fpu;
        for (const FpuModes& modes : {FpuModes{}, kSingles, kDoubles, kOnes, kPairs}) {
            const std::string text = b.text(op, 0, 0, modes);
            if (text.empty() == fpu) std::printf("    %s\n", isa::row(op).name);
            CHECK(text.empty() != fpu);
            if (text.empty()) continue;
            // One form where the bit is known, and it is asked for where it is not.
            const uint32_t flags = isa::row(op).flags;
            const bool one_form = text.find("SH_SINGLE(") == 0 || text.find("SH_DOUBLE(") == 0 || text.find("SH_ONE(") == 0 || text.find("SH_PAIR(") == 0;
            const bool sign = op == Op::fabs || op == Op::fneg;                                                         // the same in both
            const bool known = ((flags & isa::kByPr) && !sign && modes.pr != Mode::unknown) || ((flags & isa::kBySz) && modes.sz != Mode::unknown);
            CHECK(one_form == known);
        }
    }
    CHECK_EQ(rows, 39u);
    CHECK(b.problems.list().empty());
}

TEST_CASE(texts) {
    Bench b;
    SAME(b.text(Op::fadd, 4, 5), "ops::fpu::fadd(ctx, 4, 5);");
    SAME(b.text(Op::fadd, 4, 5, kSingles), "SH_SINGLE(0x8C010000) ops::fpu::fadd_s(ctx, 4, 5);");
    SAME(b.text(Op::fadd, 4, 6, kDoubles), "SH_DOUBLE(0x8C010000) ops::fpu::fadd_d(ctx, 4, 6);");
    SAME(b.text(Op::float_, 3, 0, kSingles), "SH_SINGLE(0x8C010000) ops::fpu::float_fpul_s(ctx, 3);");
    SAME(b.text(Op::ftrc, 0, 9), "ops::fpu::ftrc(ctx, 9);");
    SAME(b.text(Op::fcnvds, 0, 3), "ops::fpu::fcnvds(ctx, 6);");               // the field is the number of the pair
    SAME(b.text(Op::fsca, 7, 0), "ops::vector::fsca(ctx, 14);");
    SAME(b.text(Op::fipr, 2, 1), "SH_FIPR(8, 4);");                            // FVm is the operand that is only read
    SAME(b.text(Op::ftrv, 3, 0), "SH_FTRV(12);");

    SAME(b.text(Op::fmov_reg, 3, 8, kOnes), "SH_ONE(0x8C010000) ctx.fr[3] = ctx.fr[8];");
    SAME(b.text(Op::fmov_reg, 3, 8, kPairs), "SH_PAIR(0x8C010000) ops::fpu::move_pair(ctx, 3, 8);");
    SAME(b.text(Op::fmov_load_inc, 3, 8), "if (ctx.fpscr & kFpscrSz) { SH_LOAD_PAIR(ctx.r[8], 3); ctx.r[8] += 8u; } else { ctx.fr[3] = SH_LOAD_U32(ctx.r[8]); ctx.r[8] += 4u; }");
    SAME(b.text(Op::fmov_store_dec, 8, 3, kPairs), "SH_PAIR(0x8C010000) SH_STORE_PAIR(ctx.r[8] - 8u, 3); ctx.r[8] -= 8u;");
    SAME(b.text(Op::fmov_store_dec, 8, 3, kOnes), "SH_ONE(0x8C010000) SH_STORE_U32(ctx.r[8] - 4u, ctx.fr[3]); ctx.r[8] -= 4u;");
    SAME(b.text(Op::fmov_store_r0, 8, 3, kOnes), "SH_ONE(0x8C010000) SH_STORE_U32(ctx.r[0] + ctx.r[8], ctx.fr[3]);");
    SAME(b.text(Op::fmov_load, 3, 8, kPairs, true), "SH_PAIR(0x8C010000) SH_INNER_LOAD_PAIR(ctx.r[8], 3);");
    SAME(b.text(Op::fmov_store, 8, 3, kPairs, true), "SH_PAIR(0x8C010000) SH_INNER_STORE_PAIR(ctx.r[8], 3);");
    SAME(b.text(Op::fmov_store, 8, 3, kOnes, true), "SH_ONE(0x8C010000) SH_INNER_STORE_U32(ctx.r[8], ctx.fr[3]);");

    SAME(b.text(Op::lds_fpscr, 0, 5), "SH_WRITE_FPSCR(ctx.r[5]);");
    SAME(b.text(Op::lds_l_fpscr, 0, 5), "{ const uint32_t value = SH_LOAD_U32(ctx.r[5]); ctx.r[5] += 4u; SH_WRITE_FPSCR(value); }");
    SAME(b.text(Op::sts_l_fpul, 15, 0), "SH_STORE_U32(ctx.r[15] - 4u, ctx.fpul); ctx.r[15] -= 4u;");
    SAME(b.text(Op::frchg, 0, 0), "SH_WRITE_FPSCR(ctx.fpscr ^ kFpscrFr);");
}

TEST_MAIN_BEGIN
RUN(no_row_is_left_out);
RUN(texts);
TEST_MAIN_END
