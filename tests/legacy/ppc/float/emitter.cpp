// The text of the recompiler: no floating-point instruction is forgotten under any of the options, single-precision results go to both halves of a register of the 750
// family and others to the first, and the host changes between the Cell's two units only where the code does not know that it has.
#include "nue_test.h"
#include "recomp/float_mode.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::tool;

namespace {
constexpr uint32_t kAt = 0x1000;
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
bool in(const std::vector<Op>& list, Op op) { return std::find(list.begin(), list.end(), op) != list.end(); }

const std::vector<Op> kSingle = {Op::fadds, Op::fsubs, Op::fmuls, Op::fdivs, Op::fsqrts, Op::fres, Op::frsp, Op::fmadds, Op::fmsubs, Op::fnmadds, Op::fnmsubs};
const std::vector<Op> kDouble = {Op::fadd, Op::fsub, Op::fmul, Op::fdiv, Op::fsqrt, Op::frsqrte, Op::fmadd, Op::fmsub, Op::fnmadd, Op::fnmsub, Op::fsel, Op::fmr, Op::fneg, Op::fabs, Op::fnabs,
    Op::fctiw, Op::fctiwz, Op::fctid, Op::fctidz, Op::fcfid, Op::mffs};
const std::vector<Op> kNoRegister = {Op::fcmpu, Op::fcmpo, Op::mtfsf, Op::mtfsfi, Op::mtfsb0, Op::mtfsb1, Op::mcrfs};
// Their result is the same whether the host flushes denormal numbers or not.
const std::vector<Op> kAnyMode = {Op::fmr, Op::fneg, Op::fabs, Op::fnabs, Op::fctiwz, Op::fctidz, Op::fcfid, Op::mffs, Op::mtfsf, Op::mtfsfi, Op::mtfsb0, Op::mtfsb1, Op::mcrfs};

struct Written { bool ours; std::string text; };
Written write(Unit& u, uint32_t word) {
    Function f;
    f.address = kAt;
    f.size = 8;
    Emitter e(u, f);
    e.i = decode(word, kAt, *u.cpu);
    const bool ours = emit_float(e);
    return {ours, e.text};
}
bool balanced(const std::string& s) { return std::count(s.begin(), s.end(), '(') == std::count(s.begin(), s.end(), ')') && std::count(s.begin(), s.end(), '\n') > 0; }

TEST_CASE(every_instruction) {
    int seen = 0;
    for (const Cpu cpu : {Cpu::Cell, Cpu::Gekko, Cpu::Broadway, Cpu::Espresso})
        for (uint32_t options = 0; options < 16; ++options)
            for (size_t n = 1; n < size_t(Op::count); ++n) {
                const Op op = Op(n);
                if (!profile(cpu).has(info(op).ext)) continue;
                Unit u;
                u.cpu = &profile(cpu);
                u.options.exact_single = options & 1;
                u.options.fused_madd = options & 2;
                u.options.exact_estimates = options & 4;
                u.options.skip_flush_mode = options & 8;
                const bool single = in(kSingle, op), writes = single || in(kDouble, op), wanted = writes || in(kNoRegister, op);
                const bool records = info(op).modifiers & kRc;
                const Written w = write(u, encode(op, {3, 4, 5, 6}, wanted && records ? uint32_t(kRc) : 0u));
                bool good = w.ours == wanted && w.text.empty() != wanted && balanced(w.text) == wanted && u.problems.empty();
                if (wanted) {
                    ++seen;
                    const bool paired = cpu != Cpu::Cell;
                    good = good && has(w.text, "ctx.f3.ps1") == (single && paired) && has(w.text, " = ") == writes && has(w.text, "ctx.cr1.set(ctx.fpscr.bits >> 28);") == records;
                    const bool estimate = (op == Op::fres || op == Op::frsqrte) && u.options.exact_estimates;
                    good = good && has(w.text, "ctx.fpscr.disableFlushMode();") == (!paired && !u.options.skip_flush_mode && !in(kAnyMode, op) && !estimate);
                    good = good && has(w.text, "ppc_exact_") == (u.options.exact_single && op != Op::fres && op != Op::frsqrte && op != Op::fsel && !in(kAnyMode, op) && op != Op::fctiw &&
                                                                op != Op::fctid && op != Op::fcmpu && op != Op::fcmpo);
                }
                CHECK(good);
                if (!good) std::printf("  %s on %s, options %u: %s\n", info(op).name, profile(cpu).name, options, w.text.c_str());
            }
    CHECK_EQ(seen, 16 * ((11 + 21 + 7) + 3 * (10 + 17 + 7)));           // the 750 family has no fsqrt, fsqrts, fctid, fctidz, fcfid
}

TEST_CASE(tables_name_every_one) {                                      // whatever the table of instructions calls a floating-point register's, or FPSCR's, is in the lists above or a load or store
    for (size_t n = 1; n < size_t(Op::count); ++n) {
        const Op op = Op(n);
        const std::string name = info(op).name;
        if (info(op).ext != Ext::Base && info(op).ext != Ext::Ppc64) continue;
        bool floats = name.rfind("mtfs", 0) == 0 || name == "mffs" || name == "mcrfs";
        for (const Field f : info(op).operands) floats = floats || (f != Field::none && info(f).kind == Kind::Fpr);
        const bool memory = name.rfind("lf", 0) == 0 || name.rfind("stf", 0) == 0;
        const bool known = in(kSingle, op) || in(kDouble, op) || in(kNoRegister, op);
        CHECK(floats == (known || memory));
        if (floats != (known || memory)) std::printf("  %s\n", name.c_str());
    }
}

// How often a text switches, and with a test before it or without.
int count(const std::string& s, const char* part) {
    int n = 0;
    for (size_t at = s.find(part); at != std::string::npos; at = s.find(part, at + 1)) ++n;
    return n;
}
TEST_CASE(two_units) {
    Unit u;
    u.cpu = &profile(Cpu::Cell);
    Function f;
    f.address = kAt;
    f.size = 0x1000;
    Emitter e(u, f);
    const auto add = [&] { e.i = decode(encode(Op::fadd, {3, 4, 5}), kAt, *u.cpu); return emit_float(e); };
    CHECK(add() && add() && add());
    CHECK_EQ(count(e.text, "FlushMode"), 1);                            // nobody knows how the function was entered; then it is known
    CHECK_EQ(count(e.text, "disableFlushMode();"), 1);
    vector_mode(e);
    vector_mode(e);
    CHECK_EQ(count(e.text, "ctx.fpscr.enableFlushModeUnconditional();"), 1);
    add();
    add();
    CHECK_EQ(count(e.text, "ctx.fpscr.disableFlushModeUnconditional();"), 1);
    CHECK_EQ(count(e.text, "FlushMode"), 3);
    e.text += "loc_1040:\n";                                            // somebody comes from elsewhere
    add();
    add();
    CHECK_EQ(count(e.text, "disableFlushMode();"), 2);
    for (const char* other : {"PPC_CALL_FUNC(guest_00002000);", "PPC_CALL_INDIRECT_FUNC(0x2000);", "PPC_SAVE_CALL(PPC_CALL_FUNC(guest_00002000));", "PPC_SYSCALL();"}) {
        const int before = count(e.text, "disableFlushMode();");
        e.line("{}", other);                                            // it runs code that may leave the host in the other mode
        add();
        add();
        CHECK_EQ(count(e.text, "disableFlushMode();"), before + 1);
    }
    for (int k = 0; k < 2000; ++k) e.line("ctx.r3.u64 = ctx.r4.u64 + ctx.r5.u64;");                          // too long ago to look for: a test more does no harm
    const int before = count(e.text, "disableFlushMode();");
    add();
    CHECK_EQ(count(e.text, "disableFlushMode();"), before + 1);

    u.options.skip_flush_mode = true;
    Emitter still(u, f);
    vector_mode(still);
    scalar_mode(still);
    CHECK(still.text.empty());
    u.options.skip_flush_mode = false;
    u.cpu = &profile(Cpu::Broadway);
    Emitter one(u, f);
    vector_mode(one);
    scalar_mode(one);
    CHECK(one.text.empty());
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(tables_name_every_one);
RUN(two_units);
TEST_MAIN_END
