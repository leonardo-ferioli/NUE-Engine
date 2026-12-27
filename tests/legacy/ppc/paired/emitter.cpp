// The text of the recompiler: none of the 38 instructions of Ext::Paired is forgotten under any of the options, and quantised loads and stores name what is known of
// their GQR and go to the pipe where the analysis says so.
#include "nue_test.h"
#include "recomp/emitter.hpp"

#include <algorithm>
#include <string>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::tool;

namespace {
constexpr uint32_t kAt = 0x1000;

std::string write(Unit& u, uint32_t word, bool& ours) {
    Function f;
    f.address = kAt;
    f.size = 8;
    Emitter e(u, f);
    e.i = decode(word, kAt, *u.cpu);
    const bool paired = emit_paired(e), quantised = !paired && emit_quantized(e);
    ours = paired || quantised;
    return e.text;
}
std::string write(Unit& u, uint32_t word) { bool ours; return write(u, word, ours); }
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
bool balanced(const std::string& s) {
    return std::count(s.begin(), s.end(), '(') == std::count(s.begin(), s.end(), ')') && std::count(s.begin(), s.end(), '{') == std::count(s.begin(), s.end(), '}') &&
           std::count(s.begin(), s.end(), '\n') > 0;
}

TEST_CASE(every_instruction) {
    for (const Cpu cpu : {Cpu::Gekko, Cpu::Broadway, Cpu::Espresso})
        for (uint32_t options = 0; options < 8; ++options) {
            int seen = 0;
            for (size_t n = 1; n < size_t(Op::count); ++n) {
                const Op op = Op(n);
                if (!profile(cpu).has(info(op).ext)) continue;
                Unit u;
                u.cpu = &profile(cpu);
                u.options.exact_single = options & 1;
                u.options.fused_madd = options & 2;
                u.options.exact_estimates = options & 4;
                const bool wanted = info(op).ext == Ext::Paired, records = (info(op).modifiers & kRc) != 0;
                bool ours = false;
                const std::string text = write(u, encode(op, {3, 4, 5, 6}, wanted && records ? uint32_t(kRc) : 0u), ours);
                bool good = ours == wanted && text.empty() != wanted && u.problems.empty();
                if (wanted) {
                    ++seen;
                    good = good && balanced(text) && has(text, "ctx.cr1.set(ctx.fpscr.bits >> 28);") == records;
                    good = good && !(has(text, "ppc_exact_") && !u.options.exact_single) && has(text, "quick_madd(") == (!u.options.fused_madd && !u.options.exact_single &&
                                    (op == Op::ps_madd || op == Op::ps_madds0 || op == Op::ps_madds1 || op == Op::ps_nmadd));
                }
                CHECK(good);
                if (!good) std::printf("  %s on %s, options %u: %s\n", info(op).name, profile(cpu).name, options, text.c_str());
            }
            CHECK_EQ(seen, 38);
        }
    Unit cell;
    cell.cpu = &profile(Cpu::Cell);
    CHECK_EQ(decode(encode(Op::ps_add, {3, 4, 5}), kAt, *cell.cpu).op == Op::ps_add, false);                 // there primary opcode 4 is the vector unit
}

TEST_CASE(halves) {
    Unit u;
    u.cpu = &profile(Cpu::Gekko);
    CHECK_STR(write(u, encode(Op::ps_madds1, {3, 4, 5, 6})).c_str(), "\tctx.f3 = ppc_ps_madd(ctx.f4, ppc_ps_both1(ctx.f5), ctx.f6);\n");
    CHECK_STR(write(u, encode(Op::ps_nmsub, {3, 4, 5, 6})).c_str(), "\tctx.f3 = ppc_ps_negate(ppc_ps_msub(ctx.f4, ctx.f5, ctx.f6));\n");
    CHECK_STR(write(u, encode(Op::ps_merge10, {3, 4, 5})).c_str(), "\tctx.f3 = ppc_ps_merge<1, 0>(ctx.f4, ctx.f5);\n");
    CHECK_STR(write(u, encode(Op::ps_cmpo1, {2, 4, 5})).c_str(), "\tctx.cr2.compare(ctx.f4.ps1, ctx.f5.ps1);\n");
    CHECK_STR(write(u, encode(Op::ps_mr, {3, 4})).c_str(), "\tctx.f3 = ctx.f4;\n");
    CHECK_STR(write(u, encode(Op::ps_mr, {3, 3})).c_str(), "");
    CHECK_STR(write(u, encode(Op::dcbz_l, {0, 5})).c_str(), "\tPPC_ZERO_BLOCK(32, ctx.r5.u32);\n");
}

TEST_CASE(formats) {
    Unit u;
    u.cpu = &profile(Cpu::Gekko);
    u.options.gather_pipe = 0xCC008000;
    u.options.gqr[2] = 0x3D040806;                                      // loads u8 times 2^3, stores s8 times 2^8
    u.options.gqr[3] = 0x04070405;                                      // loads s16, stores u16
    u.options.gqr[4] = 0x00010002;                                      // invalid types
    const uint32_t load2 = encode(Op::psq_l, {3, -8, 4, 0, 2}), store2 = encode(Op::psq_stx, {3, 0, 5, 1, 2});
    // Nobody has proved anything: the register is read each time.
    CHECK_STR(write(u, load2).c_str(), "\tctx.f3 = PPC_PSQ_LOAD(0, ctx.gqr[2], ctx.r4.u32 + -8);\n");
    CHECK_STR(write(u, store2).c_str(), "\tPPC_PSQ_STORE(1, ctx.gqr[2], 0xCC008000u, ctx.r5.u32, ctx.f3);\n");
    CHECK_STR(write(u, encode(Op::psq_l, {3, 0, 0, 1, 0})).c_str(), "\tctx.f3 = PPC_PSQ_LOAD_FLOAT(1, ctx.gqr[0], 0x0u);\n");
    CHECK_STR(write(u, encode(Op::psq_stu, {3, 16, 4, 0, 0})).c_str(),
              "\t{ const uint32_t ea = ctx.r4.u32 + 16;\n\tPPC_PSQ_STORE_FLOAT(0, ctx.gqr[0], 0xCC008000u, ea, ctx.f3);\n\tctx.r4.u64 = ea; }\n");
    u.pipe_stores.insert(kAt);
    CHECK_STR(write(u, store2).c_str(), "\tPPC_PSQ_PIPE(1, ctx.gqr[2], ctx.f3);\n");
    // Proved.
    std::fill(std::begin(u.gqr_known), std::end(u.gqr_known), true);
    CHECK_STR(write(u, store2).c_str(), "\tPPC_PIPE_U8(PPC_PSQ_VALUE(int8_t, 8, 1, ctx.f3));\n");
    CHECK_STR(write(u, encode(Op::psq_st, {3, 0, 4, 0, 3})).c_str(), "\tPPC_PIPE_U32(PPC_PSQ_VALUE(uint16_t, 4, 0, ctx.f3));\n");
    CHECK_STR(write(u, encode(Op::psq_st, {3, 0, 4, 0, 0})).c_str(), "\tPPC_PIPE_U64(PPC_PSQ_VALUE(float, 0, 0, ctx.f3));\n");
    u.pipe_stores.clear();
    CHECK_STR(write(u, load2).c_str(), "\tctx.f3 = PPC_PSQ_LOAD_AS(uint8_t, -3, 0, ctx.r4.u32 + -8);\n");
    CHECK_STR(write(u, store2).c_str(), "\tPPC_PSQ_STORE_AS(int8_t, 8, 1, 0xCC008000u, ctx.r5.u32, ctx.f3);\n");
    CHECK_STR(write(u, encode(Op::psq_lux, {3, 4, 5, 0, 3})).c_str(), "\t{ const uint32_t ea = ctx.r4.u32 + ctx.r5.u32;\n\tctx.f3 = PPC_PSQ_LOAD_AS(int16_t, 4, 0, ea);\n\tctx.r4.u64 = ea; }\n");
    CHECK_STR(write(u, encode(Op::psq_lx, {3, 4, 5, 1, 4})).c_str(), "\tctx.f3 = PPC_PSQ_LOAD_AS(float, 0, 1, ctx.r4.u32 + ctx.r5.u32);\n");
    u.options.static_gqr = false;
    CHECK_STR(write(u, load2).c_str(), "\tctx.f3 = PPC_PSQ_LOAD(0, ctx.gqr[2], ctx.r4.u32 + -8);\n");
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(halves);
RUN(formats);
TEST_MAIN_END
