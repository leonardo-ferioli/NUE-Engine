// The passes over single lines and small programs: what the reader sees in a line, that it and the table of the instructions agree about every one, and what stands in
// the text afterwards: which copies are made, which saves go, and what is left alone.
#include "guest_asm.hpp"
#include "nue_test.h"
#include "passes/kept.hpp"
#include "passes/operands.hpp"
#include "passes/rewrite.hpp"
#include "passes/translated.hpp"

#include <algorithm>
#include <list>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;
using namespace nue::legacy::ppc::tool;
namespace passes = nue::legacy::ppc::tool::passes;
using passes::one;
using passes::Regs;

namespace {
constexpr uint32_t kBase = 0x80003100;
bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

passes::Line read(Cpu cpu, const char* line) {
    const Profile& p = profile(cpu);
    const passes::Reader reader(p, passes::abi(p).all | one(passes::kLr));
    static std::list<std::string> texts;                                // what the answer points into
    texts.push_back(passes::blanked(line));
    return reader.read(passes::stripped(texts.back()));
}
void line_is(Cpu cpu, const char* line, const char* use, const char* def, const char* kill) {
    const passes::Line l = read(cpu, line);
    const std::string u = passes::names(profile(cpu), l.use), d = passes::names(profile(cpu), l.def), k = passes::names(profile(cpu), l.kill);
    const int before = nue_test::failures();
    CHECK_STR(u.c_str(), use);
    CHECK_STR(d.c_str(), def);
    CHECK_STR(k.c_str(), kill);
    CHECK(l.strange.empty());
    if (nue_test::failures() != before) std::printf("    in: %s %s\n", line, l.strange.c_str());
}
TEST_CASE(lines) {
    line_is(Cpu::Cell, "\tctx.r3.u64 = ctx.r4.u64 + ctx.r5.u64;", "r4 r5", "r3", "r3");
    line_is(Cpu::Cell, "\tctx.r3.u64 = (ctx.r4.u32 << 3) | (ctx.r3.u64 & 0x7);", "r3 r4", "r3", "r3");
    line_is(Cpu::Cell, "\tctx.cr0.compare<int64_t>(ctx.r3.s64, 0, ctx.xer);", "r3 xer", "cr0", "cr0");
    line_is(Cpu::Cell, "\tctx.cr1.eq = ctx.cr0.lt | ctx.cr0.gt;", "cr0 cr1", "cr1", "");                    // the other three bits stay
    line_is(Cpu::Cell, "\tif (ctx.r3.s32 == 7) PPC_TRAP(0x80003100);", "r3", "", "");
    line_is(Cpu::Cell, "\tif (bytes > 4) ctx.r5.u64 = get(4);", "r5", "r5", "");                            // perhaps
    line_is(Cpu::Cell, "\tif (--ctx.ctr.u64, ctx.ctr.u64 != 0) {", "ctr", "ctr", "");
    line_is(Cpu::Cell, "\t{ const uint32_t ea = ctx.r4.u32 + 8;", "r4", "", "");
    line_is(Cpu::Cell, "\tctx.r4.u64 = ea; }", "", "r4", "r4");
    line_is(Cpu::Cell, "\tctx.r1.u64 = ctx.r1.u64 + 32;", "", "", "");                                      // never a local
    line_is(Cpu::Cell, "\tctx.lr = ctx.r0.u64;", "r0", "lr", "lr");
    line_is(Cpu::Cell, "\t// ctx.r3.u64 = ctx.r4.u64;", "", "", "");
    line_is(Cpu::Cell, "\tPPC_STOP(Unimplemented, 0x80003100, \"ctx.r3 (r4)\");", "", "", "");
    line_is(Cpu::Cell, "\tctx.f3.f64 = ppc_fmadd(ctx.f4.f64, ctx.f5.f64, -ctx.f6.f64);", "f4 f5 f6", "f3", "f3");
    line_is(Cpu::Cell, "\tppc_store_conditional<uint32_t>(ctx, base, ctx.r4.u32, ctx.r5.u32);", "r4 r5", "", "");
    line_is(Cpu::Cell, "\tsimde_mm_store_ps(ctx.v3.f32, simde_mm_add_ps(simde_mm_load_ps(ctx.v4.f32), simde_mm_load_ps(ctx.v5.f32)));", "v4 v5", "v3", "v3");
    line_is(Cpu::Cell, "\tsimde_mm_store_si128((simde__m128i*)ctx.v3.u8, simde_mm_load_si128((simde__m128i*)ctx.v4.u8));", "v4", "v3", "v3");
    line_is(Cpu::Cell, "\tctx.v3.u32[2] = ctx.v4.u32[1];", "v3 v4", "v3", "");
    line_is(Cpu::Cell, "\tctx.r3.u64 = ctx.cr0.get() << 28 | ctx.cr1.get() << 24 | ctx.cr2.get() << 20 | ctx.cr3.get() << 16 | ctx.cr4.get() << 12 | ctx.cr5.get() << 8 | ctx.cr6.get() << 4 | ctx.cr7.get();",
            "cr2 cr3 cr4", "r3", "r3");
    line_is(Cpu::Gekko, "\tctx.f3.ps1 = ctx.f3.f64 = ppc_single(ctx.f4.f64 + ctx.f3.f64);", "f3 f4", "f3", "f3");
    line_is(Cpu::Gekko, "\tctx.f3 = ppc_ps_add(ctx.f4, ctx.f5);", "f4 f5", "f3", "f3");
    line_is(Cpu::Gekko, "\tPPC_PSQ_STORE_FLOAT(0, ctx.gqr[0], 0x0u, ctx.r5.u32 + 8, ctx.f31);", "r5 f31", "", "");
    // The first half alone: the second is what it was, and has a bit of its own.
    const passes::Line move = read(Cpu::Gekko, "\tctx.f3.f64 = ctx.f4.f64;");
    CHECK(move.kill == one(passes::kFpr + 3) && move.use == one(passes::kFpr + 4));
    CHECK((read(Cpu::Gekko, "\tctx.f3 = ctx.f4;").kill == (one(passes::kFpr + 3) | one(passes::kHalf + 3))));
    // What it does not know keeps a function in the context.
    for (const char* line : {"\tppc_something_new(ctx, ctx.r3.u32);", "\tPPC_SOMETHING_NEW(ctx.r3.u32);", "\tctx.new_field = 3;", "\tctx.r[ctx.r3.u32].u64 = 1;", "\tPPC_RFI();"}) CHECK(!read(Cpu::Gekko, line).strange.empty());
    const passes::Line save = read(Cpu::Gekko, "\tPPC_SAVE_CALL(PPC_CALL_FUNC(guest_80003100));");
    CHECK(!save.strange.empty() && save.callee == "guest_80003100" && save.named == (one(passes::kGpr + 3) | one(passes::kGpr + 4)));
    const passes::Line call = read(Cpu::Gekko, "\tPPC_CALL_FUNC(guest_80003100);");
    CHECK(call.does == passes::Does::Call && call.callee == "guest_80003100" && !call.leaves);
    CHECK(read(Cpu::Gekko, "\tPPC_TAIL_CALL_INDIRECT_FUNC(ctx.ctr.u32 & ~3u);").leaves);
}

uint32_t a_word(Op op, uint32_t modifiers) {
    if (op == Op::mfspr) return encode(op, {5, 1});                     // XER
    if (op == Op::mtspr) return encode(op, {1, 5});
    return encode(op, {5, 6, 7, 8, 1, 2}, modifiers);
}
// For every instruction with a translation: what the text does and what the table says.
TEST_CASE(text_and_table) {
    int seen = 0, vectors = 0, unread = 0;
    for (const Cpu cpu : {Cpu::Cell, Cpu::Gekko, Cpu::Espresso}) {
        const Profile& p = profile(cpu);
        const passes::Reader reader(p, passes::abi(p).all | one(passes::kLr));
        // Registers that an instruction uses without naming them, and halves that the table counts though they may stay.
        const Regs implied = one(passes::kXerSo) | one(passes::kXerCa) | one(passes::kCtr) | one(passes::kLr) | passes::range(passes::kCr, passes::kCr + 1) | one(passes::kCr + 6);
        const Regs halves = p.paired ? passes::range(passes::kHalf, passes::kHalf + 31) : Regs{};
        for (size_t n = 1; n < size_t(Op::count); ++n) {
            const Op op = Op(n);
            if (!p.has(info(op).ext) || op == Op::rfi) continue;
            for (uint32_t modifiers = 0; modifiers < 4; ++modifiers) {
                if ((modifiers & info(op).modifiers & (kOe | kRc)) != modifiers) continue;
                const uint32_t word = a_word(op, modifiers);
                const Insn i = decode(word, 0x1000, p);
                std::string text;
                if (i.op != op || !translated(cpu, word, &text)) continue;
                ++seen;
                const bool vector = info(op).ext == Ext::Altivec;
                vectors += vector;
                const passes::Touch t = passes::touch(i, p);
                Regs use, def, kill, gives;
                std::string strange;
                for (size_t at = 0; at < text.size();) {
                    const size_t end = text.find('\n', at);
                    const std::string clean = passes::blanked(std::string_view(text).substr(at, end - at));
                    const passes::Line l = reader.read(passes::stripped(clean));
                    use |= l.use - kill;
                    def |= l.def;
                    kill |= l.kill;
                    gives |= l.gives;
                    if (!l.strange.empty()) strange = l.strange;
                    at = end + 1;
                }
                const Regs all = passes::abi(p).all;
                const bool understood = strange.empty();
                const bool nothing_new = (def - implied - t.written) == Regs{};                             // of lswi the table does not say how many
                const bool everything = text.empty() || op == Op::lswi || ((t.written & all) - def - gives - halves) == Regs{};
                const bool reads = ((use & all) - implied - t.read - t.written) == Regs{};
                if (vector) { unread += !understood || !nothing_new || !everything || !reads; continue; }  // slower when it is not understood, and right
                CHECK(understood);
                CHECK(nothing_new);
                CHECK(everything);
                CHECK(reads);
                if (understood && nothing_new && everything && reads) continue;
                std::printf("  %s on %s %s\n    text: reads %s, writes %s; table: reads %s, writes %s\n%s", tool::text(i).c_str(), p.name, strange.c_str(), passes::names(p, use).c_str(), passes::names(p, def).c_str(),
                            passes::names(p, t.read & all).c_str(), passes::names(p, t.written & all).c_str(), text.c_str());
            }
        }
    }
    std::printf("  %d instructions, %d of them of the vector unit, of which %d are not understood\n", seen, vectors, unread);
    CHECK(seen > 600);
}

// ---- small programs
struct Recompiled {
    Unit unit;
    Texts before, texts;
    std::string of(const char* name) const {
        for (const FunctionSeed& f : unit.program.functions) if (f.name == name) return texts.at(f.address);
        return "(no such function)";
    }
};
enum Which { kAll, kKeptOnly, kNoLink };
Recompiled recompile(const Code& c, Which which = kAll, std::initializer_list<uint32_t> flat = {}) {
    Recompiled r;
    Unit& u = r.unit;
    u.program = c.program(c.functions()[0].address);
    u.cpu = &profile(u.program.cpu);
    u.options.flat_functions = flat;
    Options& o = u.options;
    o.non_volatile_as_local = o.cr_as_local = true;
    o.volatile_as_local = o.xer_as_local = o.ctr_as_local = which != kKeptOnly;
    o.elide_return_lr = which == kAll;
    find_functions(u);
    settle_functions(u);
    for (const auto& [address, f] : u.functions) r.texts.emplace(address, translate(u, f));
    r.before = r.texts;
    improve(u, r.texts);
    return r;
}
std::vector<Word> framed(std::vector<Word> body) {
    std::vector<Word> w = {mflr(0), i(Op::stwu, 1, -32, 1), i(Op::stw, 0, 36, 1), i(Op::stw, 31, 28, 1)};
    w.insert(w.end(), body.begin(), body.end());
    for (const Word& e : {i(Op::lwz, 31, 28, 1), i(Op::lwz, 0, 36, 1), mtlr(0), i(Op::addi, 1, 1, 32), blr()}) w.push_back(e);
    return w;
}

TEST_CASE(what_is_left) {
    Code c(Cpu::Gekko, kBase);
    c.function("caller", framed({mr(31, 4), li(5, 9), bl("callee"), i(Op::add, 3, 3, 31)}));
    c.function("callee", {i(Op::addi, 3, 3, 1), i(Op::cmpi, 0, 0, 3, 5), blr()});
    const Recompiled r = recompile(c);
    const std::string caller = r.of("caller"), callee = r.of("callee");
    CHECK(!has(caller, "ctx.r31") && !has(caller, "u32 + 28"));         // neither saved nor restored
    CHECK(!has(caller, "ctx.r5") && has(caller, "r5.s64 = 9;"));       // nobody reads r5
    CHECK(!has(caller, "ctx.r3 = r3; \n\tPPC_CALL"));                    // r3 is still in the context, where the caller's caller put it
    CHECK(has(caller, "PPCRegister r4 = ctx.r4;") && has(caller, "PPCRegister r31{};"));
    CHECK(has(caller, "PPC_STACK_STORE_U32(ctx.r1.u32 + 36, uint32_t(r0.u64));"));                          // LR lies in the frame, for whoever walks it
    CHECK(has(caller, "ctx.lr = 0x8000311C;") && !has(caller, "ctx.lr = r0.u64;") && !has(caller, "LOAD_U32(ctx.r1.u32 + 36)"));
    CHECK(has(callee, "PPCRegister r3 = ctx.r3;") && has(callee, "ctx.r3 = r3; \n\treturn;"));
    CHECK(!has(callee, "ctx.cr0"));

    const Recompiled kept = recompile(c, kKeptOnly);
    CHECK(has(kept.of("caller"), "ctx.r3.u64 = ctx.r3.u64 + r31.u64;") && has(kept.of("caller"), "ctx.lr = ctx.r0.u64;"));
    CHECK(recompile(c, kNoLink).of("caller").find("ctx.lr = r0.u64;") != std::string::npos);
}
TEST_CASE(who_reads_lr) {
    Code c(Cpu::Gekko, kBase);
    c.function("where", {mflr(12), bl("framed"), mflr(3), mtlr(12), blr()});
    c.function("framed", framed({li(31, 1)}));
    const Recompiled r = recompile(c);
    CHECK(has(r.of("framed"), "ctx.lr = r0.u64;"));                    // LR after the call is a number that somebody uses
    CHECK(!has(r.of("where"), "ctx.lr = r12.u64;"));
}
TEST_CASE(registers_lent) {
    // `taker` reads r31 of its caller, which has it in a local: the context gets it for the time of the call.
    Code c(Cpu::Espresso, kBase);
    c.function("giver", framed({mr(31, 3), bl("taker")}));
    c.function("taker", {i(Op::add, 3, 3, 31), blr()});
    const std::string giver = recompile(c).of("giver");
    CHECK(has(giver, "his_r31 = ctx.r31; ctx.r31 = r31;") && has(giver, "ctx.r31 = his_r31; }"));
    CHECK(!has(giver, "u32 + 28"));
}
TEST_CASE(left_alone) {
    Code c(Cpu::Gekko, kBase);
    c.function("flat", framed({mr(31, 3), bl("other")}));
    c.function("other", {li(3, 5), blr()});
    const Recompiled r = recompile(c, kAll, {kBase});
    CHECK(r.texts.at(kBase) == r.before.at(kBase));
    CHECK(has(r.of("other"), "ctx.r3 = r3; "));
    // A line that the reader does not know.
    Recompiled n;
    n.unit.program = c.program(kBase);
    n.unit.cpu = &profile(Cpu::Gekko);
    n.unit.options.volatile_as_local = n.unit.options.non_volatile_as_local = true;
    find_functions(n.unit);
    for (const auto& [address, f] : n.unit.functions) n.texts.emplace(address, "PPC_FUNC(" + f.name + ") {\n\tctx.r5.u64 = ctx.r31.u64;\n\tppc_something_new(ctx);\n\treturn;\n}\n\n");
    const Texts before = n.texts;
    improve(n.unit, n.texts);
    CHECK(n.texts == before);
}
TEST_CASE(around_a_change_of_mode) {
    Code c(Cpu::Gekko, kBase);
    c.function("two", {i(Op::fdiv, 3, 1, 2), i(Op::mtfsfi, 7, 2), i(Op::fdiv, 4, 1, 2), i(Op::fadd, 1, 3, 4), blr()});
    const std::string text = recompile(c).of("two");
    const size_t change = text.find("ppc_write_fpscr"), before = text.find("__asm__"), after = text.find("__asm__", change);
    CHECK(before < change && after != std::string::npos);
    CHECK(has(text, "__asm__ __volatile__(\"\" : \"+m\"(f1)); __asm__ __volatile__(\"\" : \"+m\"(f2)); __asm__ __volatile__(\"\" : \"+m\"(f3)); \n\tppc_write_fpscr"));
}
TEST_CASE(where_two_units_take_turns) {
    Code c(Cpu::Cell, kBase);
    c.function("two", {i(Op::fadd, 3, 1, 2), i(Op::cmpi, 0, 0, 3, 0), beq(2), i(Op::fadd, 3, 3, 1), i(Op::fadd, 1, 3, 1), blr()});
    const std::string text = recompile(c).of("two");
    CHECK(has(text, "const bool turns = (ctx.fpscr.csr & PPCFPSCRRegister::kFlushMask) != 0;\n\tif (turns) [[unlikely]] { __asm__ __volatile__(\"\" : \"+m\"(f1)); "));
    CHECK(read(Cpu::Cell, "\tppc_vectorFlushMode(ctx.fpscr, ctx.vscr);").does == passes::Does::Unit && read(Cpu::Cell, "\tppc_vectorFlushMode(ctx.fpscr, ctx.vscr);").strange.empty());
}
TEST_CASE(a_trap_sees_the_registers) {
    Code c(Cpu::Gekko, kBase);
    c.function("checks", {li(5, 3), i(Op::twi, 4, 3, 0), i(Op::add, 3, 3, 5), blr()});
    CHECK(has(recompile(c).of("checks"), "PPC_TRAP(0x80003104); }") && has(recompile(c).of("checks"), "{ ctx.r5 = r5; PPC_TRAP("));
}

// Which registers a function gives back, by its instructions.
TEST_CASE(given_back) {
    Code c(Cpu::Gekko, kBase);
    c.function("saves", framed({li(31, 1)}));
    c.function("forgets", {li(31, 1), blr()});
    c.function("on_one_way", {i(Op::cmpi, 0, 0, 3, 0), beq(2), li(30, 1), blr()});
    c.function("other_place", {i(Op::stwu, 1, -32, 1), i(Op::stw, 31, 28, 1), li(31, 1), i(Op::lwz, 31, 24, 1), i(Op::addi, 1, 1, 32), blr()});
    c.function("overwritten", {i(Op::stwu, 1, -32, 1), i(Op::stw, 31, 28, 1), li(31, 1), i(Op::sth, 3, 30, 1), i(Op::lwz, 31, 28, 1), i(Op::addi, 1, 1, 32), blr()});
    c.function("looks_at_it", {i(Op::stwu, 1, -32, 1), i(Op::stw, 31, 28, 1), li(31, 1), i(Op::lwz, 3, 28, 1), i(Op::lwz, 31, 28, 1), i(Op::addi, 1, 1, 32), blr()});
    c.function("calls_forgets", {mflr(12), bl("forgets"), mtlr(12), blr()});
    c.function("protects", framed({bl("forgets")}));
    c.function("half", {i(Op::stwu, 1, -32, 1), i(Op::stfd, 31, 16, 1), i(Op::fmr, 31, 1), i(Op::lfd, 31, 16, 1), i(Op::addi, 1, 1, 32), blr()});
    c.function("several", {i(Op::stwu, 1, -32, 1), i(Op::stmw, 29, 20, 1), li(29, 0), li(30, 0), li(31, 0), i(Op::lmw, 29, 20, 1), i(Op::addi, 1, 1, 32), blr()});
    Unit u;
    u.program = c.program(kBase);
    u.cpu = &profile(Cpu::Gekko);
    find_functions(u);
    const Regs theirs = passes::abi(*u.cpu).kept;
    const auto kept = passes::find_kept(u, theirs);
    const auto check = [&](const char* name, const char* reads, const char* changes, const char* idle) {
        const passes::Kept& k = kept.at(c.address(name));
        const std::string r = passes::names(*u.cpu, k.reads), w = passes::names(*u.cpu, k.changes), l = passes::names(*u.cpu, k.idle_registers);
        const int before = nue_test::failures();
        CHECK_STR(r.c_str(), reads);
        CHECK_STR(w.c_str(), changes);
        CHECK_STR(l.c_str(), idle);
        if (nue_test::failures() != before) std::printf("    of %s\n", name);
    };
    check("saves", "", "", "r31");
    check("forgets", "", "r31", "");
    check("on_one_way", "", "r30", "");
    check("other_place", "r31", "r31", "");                             // saved, and never put back
    check("overwritten", "r31", "r31", "");
    check("looks_at_it", "r31", "", "");
    check("calls_forgets", "", "r31", "");
    check("protects", "", "", "r31");
    check("several", "", "", "r29 r30 r31");
    // The table does not say that fmr leaves the second half alone, so that half counts as changed; the first is given back.
    const passes::Kept& half = kept.at(c.address("half"));
    CHECK(half.changes == one(passes::kHalf + 31) && half.idle_registers == one(passes::kFpr + 31));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(lines);
RUN(text_and_table);
RUN(what_is_left);
RUN(who_reads_lr);
RUN(registers_lent);
RUN(left_alone);
RUN(around_a_change_of_mode);
RUN(where_two_units_take_turns);
RUN(a_trap_sees_the_registers);
RUN(given_back);
TEST_MAIN_END
