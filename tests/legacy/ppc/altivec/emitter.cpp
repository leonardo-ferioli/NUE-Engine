// The text of the recompiler: no vector instruction is forgotten under any of the options, the host is switched to the vector unit's mode only where the code does not
// know that it is there, SAT is kept only where the program can see it, and the parts of an unaligned access are joined when they belong together and only then.
#include "altivec/list.hpp"
#include "guest_asm.hpp"
#include "nue_test.h"
#include "recomp/float_mode.hpp"
#include "recomp/vector_pairs.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::tool;
namespace guest = nue::legacy::ppc::test;

namespace {
constexpr uint32_t kAt = 0x1000;
constexpr bool (*kGroups[])(Emitter&) = {&emit_vector_integer, &emit_vector_float, &emit_vector_permute, &emit_vector_memory};
bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
int count(const std::string& s, const std::string& part) {
    int n = 0;
    for (size_t at = s.find(part); at != std::string::npos; at = s.find(part, at + 1)) ++n;
    return n;
}
bool balanced(const std::string& s) { return std::count(s.begin(), s.end(), '(') == std::count(s.begin(), s.end(), ')') && std::count(s.begin(), s.end(), '\n') > 0; }

// A program with one function.
struct One {
    Unit unit;
    Function function;
    explicit One(const std::vector<guest::Word>& code) {
        guest::Code c(Cpu::Cell, kAt);
        c.function("f", code);
        unit.program = c.program(kAt);
        unit.cpu = &profile(Cpu::Cell);
        function.address = kAt;
        function.size = uint32_t(code.size()) * 4;
        function.name = "f";
        unit.functions.emplace(kAt, function);
    }
    std::string text() { return translate(unit, function); }
};

const std::vector<Op> kSaturate = {Op::vaddubs, Op::vadduhs, Op::vadduws, Op::vaddsbs, Op::vaddshs, Op::vaddsws, Op::vsububs, Op::vsubuhs, Op::vsubuws, Op::vsubsbs, Op::vsubshs, Op::vsubsws,
    Op::vmhaddshs, Op::vmhraddshs, Op::vmsumuhs, Op::vmsumshs, Op::vsum4ubs, Op::vsum4sbs, Op::vsum4shs, Op::vsum2sws, Op::vsumsws, Op::vpkuhus, Op::vpkuwus, Op::vpkshus, Op::vpkswus, Op::vpkshss,
    Op::vpkswss, Op::vctsxs, Op::vctuxs};
const std::vector<Op> kInTheUnitsMode = {Op::vaddfp, Op::vsubfp, Op::vmaddfp, Op::vnmsubfp, Op::vmaxfp, Op::vminfp, Op::vcmpeqfp, Op::vcmpgefp, Op::vcmpgtfp, Op::vcmpbfp, Op::vrfip, Op::vrfim,
    Op::vcfsx, Op::vcfux, Op::mtvscr};
const std::vector<Op> kEstimates = {Op::vrefp, Op::vrsqrtefp, Op::vlogefp, Op::vexptefp};
bool in(const std::vector<Op>& list, Op op) { return std::find(list.begin(), list.end(), op) != list.end(); }

TEST_CASE(every_instruction) {
    int seen = 0;
    for (uint32_t options = 0; options < 32; ++options)
        for (size_t n = 1; n < size_t(Op::count); ++n) {
            const Op op = Op(n);
            if (info(op).ext != Ext::Altivec) continue;
            const bool shows = options & 16;
            One one({guest::nop(), shows ? guest::i(Op::mfvscr, 0) : guest::nop(), guest::blr()});
            uint32_t word = info(op).pattern;
            int32_t next = 3;
            for (const Field f : info(op).operands)
                if (f != Field::none) word |= (info(f).kind == Kind::Number ? 1u : uint32_t(next++)) << (32 - info(f).part[0].last);
            Unit& u = one.unit;
            u.options.exact_single = options & 1;
            u.options.fused_madd = options & 2;
            u.options.exact_estimates = options & 4;
            u.options.skip_flush_mode = options & 8;
            Emitter e(u, one.function);
            e.i = decode(word, kAt, *u.cpu);
            int groups = 0;
            for (const auto group : kGroups) groups += group(e);
            const std::string name = info(op).name, &text = e.text;
            const bool hint = op == Op::dst || op == Op::dstst || op == Op::dss, memory = guest::has_field(op, Field::rB) && !hint;
            bool good = e.i.op == op && groups == 1 && text.empty() == hint && u.problems.empty();
            if (!hint) {
                ++seen;
                good = good && balanced(text);
                const bool stores = has(name, "stv") && name[0] == 's';
                good = good && has(text, "ctx.v3 = ") == (!stores && op != Op::mtvscr);
                good = good && has(text, memory ? "ctx.r4.u32 + ctx.r5.u32" : op == Op::mfvscr || op == Op::mtvscr ? "vscr" : name.substr(1));
                good = good && has(text, "FlushMode") == (!u.options.skip_flush_mode && (in(kInTheUnitsMode, op) || (in(kEstimates, op) && !u.options.exact_estimates)));
                if (in(kSaturate, op)) good = good && has(text, "ctx.vscr") == shows && has(text, "kPpcNoSat") != shows;                             // the guest has an mfvscr, or not
                else good = good && !has(text, "kPpcNoSat");
                const bool sum = op == Op::vmaddfp || op == Op::vnmsubfp;
                good = good && has(text, "ppc_exact_") == (u.options.exact_single && (sum || op == Op::vaddfp || op == Op::vsubfp));
                good = good && has(text, "ppc_vquick_") == ((sum && !u.options.exact_single && !u.options.fused_madd) || (in(kEstimates, op) && !u.options.exact_estimates));
            }
            CHECK(good);
            if (!good) std::printf("  %s, options %u, %d groups: %s\n", info(op).name, options, groups, text.c_str());
        }
    CHECK_EQ(seen, 32 * (167 - 3));
}

TEST_CASE(other_processors_have_none) {
    for (const Cpu cpu : {Cpu::Gekko, Cpu::Broadway, Cpu::Espresso}) CHECK(!profile(cpu).has(Ext::Altivec));
}

TEST_CASE(shapes) {                                                     // operands in the order of the assembler, numbers as template arguments
    const auto line = [](const guest::Word& w) { std::string s = One({w, guest::blr()}).text(); return s.substr(s.find('\t')); };
    CHECK(has(line(guest::i(Op::vperm, 1, 2, 3, 4)), "\tctx.v1 = ppc_vperm(ctx.v2, ctx.v3, ctx.v4);\n"));
    CHECK(has(line(guest::i(Op::vmaddfp, 1, 2, 3, 4)), "\tctx.v1 = ppc_vmaddfp(ctx.v2, ctx.v3, ctx.v4);\n"));                                         // vD, vA, vC, vB
    CHECK(has(line(guest::i(Op::vsldoi, 1, 2, 3, 12)), "\tctx.v1 = ppc_vsldoi<12>(ctx.v2, ctx.v3);\n"));
    CHECK(has(line(guest::i(Op::vspltisw, 1, -5)), "\tctx.v1 = ppc_vspltisw<-5>();\n"));
    CHECK(has(line(guest::i(Op::vctsxs, 1, 2, 7)), "\tctx.v1 = ppc_vctsxs<7>(kPpcNoSat, ctx.v2);\n"));
    CHECK(has(line(guest::i(Op::vcmpequw, {1, 2, 3}, kRcAv)), "\tctx.v1 = ppc_vcmpequw(ctx.v2, ctx.v3);\n\tctx.cr6.set(ppc_vcr6(ctx.v1));\n"));
    CHECK(has(line(guest::i(Op::vcmpbfp, {1, 2, 3}, kRcAv)), "\tctx.cr6.set(ppc_vcr6_bounds(ctx.v1));\n"));
    CHECK(has(line(guest::i(Op::vor, 1, 2, 2)), "\tctx.v1 = ctx.v2;\n"));
    CHECK(has(line(guest::i(Op::vxor, 1, 2, 2)), "\tctx.v1 = PPCVRegister{};\n"));
    CHECK(has(line(guest::i(Op::lvx, 1, 0, 3)), "\tctx.v1 = PPC_GUEST_VLX(ctx.r3.u32);\n"));
    CHECK(has(line(guest::i(Op::stvewx, 1, 2, 3)), "\tPPC_GUEST_VSTEX(uint32_t, ctx.r2.u32 + ctx.r3.u32, ctx.v1);\n"));
    CHECK(!has(line(guest::i(Op::vor, 1, 1, 1)), "ctx.v1"));
}

TEST_CASE(two_units) {
    const guest::Word vector = guest::i(Op::vaddfp, 3, 4, 5), scalar = guest::i(Op::fadd, 3, 4, 5), round = guest::i(Op::mtfsfi, 7, 1);
    const auto switches = [](const std::vector<guest::Word>& code) { const std::string s = One(code).text(); return std::pair(count(s, "ppc_vectorFlushMode(ctx.fpscr, ctx.vscr);"), count(s, "ctx.fpscr.disableFlushMode")); };
    using P = std::pair<int, int>;
    CHECK(switches({vector, vector, vector, guest::blr()}) == P(1, 0));
    CHECK(switches({vector, scalar, scalar, vector, guest::blr()}) == P(2, 1));
    CHECK(switches({vector, round, vector, vector, guest::blr()}) == P(2, 0));                               // FPSCR reached the host
    CHECK(switches({vector, guest::bl("f"), vector, guest::blr()}) == P(2, 0));                              // and so may another function
    CHECK(switches({vector, guest::i(Op::vrefp, 3, 4), guest::i(Op::vctsxs, 3, 4, 0), guest::i(Op::vperm, 3, 4, 5, 6), guest::blr()}) == P(1, 0));
    CHECK(switches({guest::i(Op::vrefp, 3, 4), guest::i(Op::vctsxs, 3, 4, 0), guest::i(Op::vrfin, 3, 4), guest::blr()}) == P(0, 0));
    CHECK(switches({guest::i(Op::mtvscr, 3), vector, guest::blr()}) == P(1, 0));                             // it changes the mode itself, and that is known
    CHECK(switches({vector, guest::i(Op::mtvscr, 3), vector, scalar, guest::blr()}) == P(2, 1));
}

TEST_CASE(pairs) {
    using guest::blr; using guest::i; using guest::li; using guest::nop;
    const auto text = [](const std::vector<guest::Word>& code) { return One(code).text(); };
    const guest::Word left = i(Op::lvlx, 0, 0, 4), right = i(Op::lvrx, 1, 4, 6), join = i(Op::vor, 3, 0, 1);
    const auto joined = [&](const std::vector<guest::Word>& code) { return count(text(code), "PPC_GUEST_VJOIN("); };

    const std::string s = text({left, right, join, blr()});
    CHECK(has(s, "\tctx.v0 = PPC_GUEST_VLLX_JOINED(ctx.r4.u32);\n\tctx.v1 = PPC_GUEST_VLRX_JOINED(ctx.r4.u32 + ctx.r6.u32);\n"));
    CHECK(has(s, "\tctx.v3 = PPC_GUEST_VJOIN(ctx.r4.u32, ctx.r4.u32 + ctx.r6.u32, ctx.v0, ctx.v1);\n"));
    CHECK(has(text({right, left, i(Op::vor, 3, 1, 0), blr()}), "\tctx.v3 = PPC_GUEST_VJOIN(ctx.r4.u32, ctx.r4.u32 + ctx.r6.u32, ctx.v1, ctx.v0);\n"));
    CHECK_EQ(joined({left, li(7, 1), i(Op::lvx, 9, 0, 8), right, i(Op::vaddubm, 8, 9, 9), join, blr()}), 1); // what does not touch them may stand between
    CHECK_EQ(joined({left, right, join, i(Op::vor, 5, 0, 1), blr()}), 2);
    CHECK_EQ(joined({i(Op::stvx, 9, 0, 8), left, right, join, i(Op::stvx, 9, 0, 8), blr()}), 1);

    for (const guest::Word& between : {i(Op::stvx, 9, 0, 8), i(Op::stw, 9, 0, 8), i(Op::addi, 4, 4, 16), i(Op::lwzu, 9, 4, 6), i(Op::lvx, 0, 0, 8), guest::bl("f"), i(Op::eieio)}) {
        const std::string t = text({left, right, between, join, blr()});
        CHECK_EQ(count(t, "JOIN"), 0);
        CHECK(has(t, "PPC_GUEST_VLLX(") && has(t, "ctx.v3 = ppc_vor(ctx.v0, ctx.v1);"));
    }
    CHECK_EQ(joined({left, left, join, blr()}), 0);
    CHECK_EQ(joined({left, i(Op::lvlx, 1, 4, 6), join, blr()}), 0);     // two left ones
    CHECK_EQ(joined({right, join, blr()}), 0);
    CHECK_EQ(joined({guest::beq(2), left, right, join, blr()}), 0);     // a jump to the lvrx leaves the lvlx out
    CHECK_EQ(joined({guest::beq(1), left, right, join, blr()}), 1);     // one to the lvlx does not
    CHECK_EQ(joined({guest::beq(3), left, right, join, blr()}), 0);

    const guest::Word first = i(Op::stvlx, 3, 0, 4), second = i(Op::stvrx, 3, 4, 6);
    const auto stores = [&](const std::vector<guest::Word>& code) {
        const std::string t = text(code);
        return std::pair(count(t, "PPC_GUEST_VSTORE_JOINED("), count(t, "PPC_GUEST_VSTLX(") + count(t, "PPC_GUEST_VSTRX("));
    };
    using P = std::pair<int, int>;
    CHECK(has(text({first, second, blr()}), "\tPPC_GUEST_VSTORE_JOINED(ctx.r4.u32, ctx.r4.u32 + ctx.r6.u32, ctx.v3);\n"));
    CHECK(has(text({second, first, blr()}), "\tPPC_GUEST_VSTORE_JOINED(ctx.r4.u32, ctx.r4.u32 + ctx.r6.u32, ctx.v3);\n"));
    CHECK(stores({first, li(7, 1), i(Op::vaddubm, 8, 3, 3), second, blr()}) == P(1, 0));
    CHECK(stores({first, second, i(Op::stvlx, 3, 0, 5), blr()}) == P(1, 1));
    CHECK(stores({first, second, first, second, blr()}) == P(2, 0));
    CHECK(stores({first, blr()}) == P(0, 1));
    CHECK(stores({first, first, blr()}) == P(0, 2));
    CHECK(stores({first, i(Op::stvrx, 2, 4, 6), blr()}) == P(0, 2));    // another register
    for (const guest::Word& between : {i(Op::lvx, 9, 0, 8), i(Op::lwz, 9, 0, 8), i(Op::stw, 9, 0, 8), i(Op::addi, 4, 4, 16), i(Op::vaddubm, 3, 3, 3), guest::bl("f"), i(Op::sync, 0)})
        CHECK(stores({first, between, second, blr()}) == P(0, 2));
    CHECK(stores({guest::beq(2), first, second, blr()}) == P(0, 2));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(other_processors_have_none);
RUN(shapes);
RUN(two_units);
RUN(pairs);
TEST_MAIN_END
