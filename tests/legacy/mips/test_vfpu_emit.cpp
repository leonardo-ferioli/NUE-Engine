// The text that the tool writes for the PSP's own instructions: that no word of the decoder's table for this processor is left without a translation, that the assembler of the tests, the decoder and the register
// numbers mean the same things by the same names, what an instruction looks like, and where a prefix is folded into its user, where it is looked up when the program runs, and that both sides agree. What the text does:
// test_vfpu, test_vfpu_flow, test_allegrex.
#include "emit/groups.hpp"

#include "mips/asm/allegrex.hpp"
#include "nue_legacy/mips/ops/vfpu_lanes.hpp"
#include "nue_test.h"
#include "vfpu_forms.hpp"

#include <functional>
#include <set>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::recomp;
using nue::legacy::mips::test::Assembler;
namespace unit = nue::legacy::mips::test::vfpu;
namespace general = nue::legacy::mips::test;

namespace {
constexpr uint32_t kStart = 0x00100000;

// A program with one function, and the text of its instructions one by one
struct Bench {
    Program program;
    Config config;
    Analysis analysis;
    Problems problems;
    Bench() {
        program.profile = Profile::allegrex;
        program.sections.resize(1);
        program.sections[0].name = ".text";
        program.sections[0].address = kStart;
        program.sections[0].code = true;
        analysis.functions.resize(1);
        analysis.functions[0].address = kStart;
        analysis.functions[0].size = 4;
    }
    explicit Bench(const std::function<void(Assembler&, Bench&)>& write) : Bench() {
        Assembler a(kStart);
        write(a, *this);
        program.sections[0].bytes = a.finish();
        analysis.functions[0].size = uint32_t(program.sections[0].bytes.size());
        for (Assembler::Label l : wanted_) analysis.functions[0].labels.insert(a.address_of(l));
    }
    void label(Assembler::Label l) { wanted_.push_back(l); }                              // which places the analysis would have found
    Instruction at(uint32_t n) const {
        uint32_t word = 0;
        for (uint32_t k = 0; k < 4; ++k) word |= uint32_t(program.sections[0].bytes[4 * n + k]) << 8 * k;
        return decode(program.profile, kStart + 4 * n, word);
    }
    std::string text(const Instruction& i) {
        std::string out;
        Unit u(program, config, analysis, 0, out, problems);
        translate(u, i);
        return out;
    }
    std::string text(uint32_t n) { return text(at(n)); }
    bool translated(uint32_t word, std::string* name) {
        const Instruction i = decode(program.profile, kStart, word);
        *name = i.valid ? i.text() : "";
        std::string out;
        Unit u(program, config, analysis, 0, out, problems);
        if (i.branch()) return condition_integer(u, i, &out) || condition_fpu(u, i, &out) || condition_vfpu(u, i, &out);
        const size_t before = problems.list().size();
        translate(u, i);
        return problems.list().size() == before;
    }

private:
    std::vector<Assembler::Label> wanted_;
};

void expect(const std::function<void(Assembler&)>& append, const char* wanted) {
    Bench b([&](Assembler& a, Bench&) { append(a); });
    CHECK_STR(b.text(0).c_str(), wanted);
    CHECK(b.problems.list().empty());
}
bool own(RabbitizerInstrId id) { return id > RABBITIZER_INSTR_ID_r4000allegrex_INVALID && id < RABBITIZER_INSTR_ID_r4000allegrex_USERDEF_00; }
}  // namespace

// Every word whose upper and lower fields choose an instruction, with registers and without. All that the table of this processor has is met, and all but three have a translation: those three stop the processor and
// mask interrupts, which only the kernel can do.
TEST_CASE(no_word_is_left) {
    Bench b;
    std::set<RabbitizerInstrId> met, left;
    const auto look = [&](uint32_t word) {
        const Instruction i = decode(Profile::allegrex, kStart, word);
        if (!i.valid || !own(i.id)) return;
        met.insert(i.id);
        std::string name;
        if (b.translated(word, &name)) return;
        if (left.insert(i.id).second && i.op() != 0x1C) std::printf("  %08X: %s\n", unsigned(word), name.c_str());
    };
    const uint32_t registers[] = {0, 5, 0x0600, 0x0605, 0x7F7F, 0x5E00, 0x0025};
    for (const uint32_t op : {0x18u, 0x19u, 0x1Bu, 0x34u, 0x37u, 0x3Cu}) for (uint32_t upper = 0; upper < 1024; ++upper) for (uint32_t size = 0; size < 4; ++size) for (const uint32_t r : registers) {
        look(op << 26 | upper << 16 | (size & 1) << 7 | (size >> 1) << 15 | r);
    }
    for (uint32_t low = 0; low < 0x10000; ++low) look(0xFFFF0000u | low);
    for (const uint32_t op : {0x32u, 0x35u, 0x36u, 0x3Au, 0x3Du, 0x3Eu}) for (uint32_t low = 0; low < 4; ++low) look(op << 26 | 29u << 21 | 7u << 16 | 0x20 | low);
    for (uint32_t move = 0; move < 32; ++move) for (uint32_t rt = 0; rt < 32; ++rt) for (uint32_t low = 0; low < 256; ++low) look(0x12u << 26 | move << 21 | rt << 16 | low);
    for (const uint32_t op : {0x00u, 0x1Cu, 0x1Fu}) for (uint32_t function = 0; function < 64; ++function) for (uint32_t sa = 0; sa < 32; ++sa) for (const uint32_t r : {0x00851000u, 0x00051000u, 0x00801000u, 0x00850000u, 0x00251000u, 0x00050000u, 0u}) {
        look(op << 26 | r | sa << 6 | function);
    }
    CHECK_EQ(met.size(), size_t(RABBITIZER_INSTR_ID_r4000allegrex_USERDEF_00 - RABBITIZER_INSTR_ID_r4000allegrex_INVALID - 1));
    const std::set<RabbitizerInstrId> kernel = {RABBITIZER_INSTR_ID_r4000allegrex_sleep, RABBITIZER_INSTR_ID_r4000allegrex_mfie, RABBITIZER_INSTR_ID_r4000allegrex_mtie};
    CHECK(left == kernel);
}

// The names that the decoder has for the words of the test's assembler, and for register numbers.
TEST_CASE(names) {
    for (const vfpu_guest::Form& f : vfpu_guest::forms()) {
        Bench b([&](Assembler& a, Bench&) { f.append(a, 0, 4, 8); });
        const Instruction i = b.at(0);
        CHECK(i.valid);
        std::string name = RabbitizerInstrId_getOpcodeName(i.id);
        for (char& c : name) if (c == '.') c = '_';
        CHECK_STR(name.c_str(), f.name.c_str());
    }
    const auto named = [](const std::function<void(Assembler&)>& append, const char* wanted) {
        Bench b([&](Assembler& a, Bench&) { append(a); });
        CHECK(b.at(0).valid);
        CHECK_STR(RabbitizerInstrId_getOpcodeName(b.at(0).id), wanted);
    };
    using general::a0; using general::t0; using general::v0; using general::a1; using general::zero;
    named([](Assembler& a) { unit::lv_s(a, 5, 8, a0); }, "lv.s");       named([](Assembler& a) { unit::sv_s(a, 5, 8, a0); }, "sv.s");       named([](Assembler& a) { unit::lv_q(a, 5, 8, a0); }, "lv.q");
    named([](Assembler& a) { unit::sv_q(a, 5, 8, a0); }, "sv.q");       named([](Assembler& a) { unit::lvl_q(a, 5, 8, a0); }, "lvl.q");     named([](Assembler& a) { unit::lvr_q(a, 5, 8, a0); }, "lvr.q");
    named([](Assembler& a) { unit::svl_q(a, 5, 8, a0); }, "svl.q");     named([](Assembler& a) { unit::svr_q(a, 5, 8, a0); }, "svr.q");     named([](Assembler& a) { unit::mfv(a, t0, 5); }, "mfv");
    named([](Assembler& a) { unit::mtv(a, t0, 5); }, "mtv");            named([](Assembler& a) { unit::mfvc(a, t0, 3); }, "mfvc");          named([](Assembler& a) { unit::mtvc(a, t0, 3); }, "mtvc");
    named([](Assembler& a) { unit::vmfvc(a, 5, 3); }, "vmfvc");         named([](Assembler& a) { unit::vmtvc(a, 3, 5); }, "vmtvc");         named([](Assembler& a) { unit::vpfxs(a, 0xE4); }, "vpfxs");
    named([](Assembler& a) { unit::vpfxt(a, 0xE4); }, "vpfxt");         named([](Assembler& a) { unit::vpfxd(a, 0); }, "vpfxd");            named([](Assembler& a) { unit::vrnds(a, 5); }, "vrnds.s");
    named([](Assembler& a) { unit::vrndi(a, 4, 5); }, "vrndi.q");       named([](Assembler& a) { unit::vrndf1(a, 3, 5); }, "vrndf1.t");     named([](Assembler& a) { unit::vrndf2(a, 2, 5); }, "vrndf2.p");
    named([](Assembler& a) { unit::vnop(a); }, "vnop");                 named([](Assembler& a) { unit::vsync(a); }, "vsync");               named([](Assembler& a) { unit::vflush(a); }, "vflush");
    named([](Assembler& a) { unit::vsync2(a); }, "vsync2");             named([](Assembler& a) { unit::bvf(a, 3, a.bound()); }, "bvf");     named([](Assembler& a) { unit::bvt(a, 3, a.bound()); }, "bvt");
    named([](Assembler& a) { unit::bvfl(a, 3, a.bound()); }, "bvfl");   named([](Assembler& a) { unit::bvtl(a, 3, a.bound()); }, "bvtl");
    namespace own_ = general::allegrex;
    named([](Assembler& a) { own_::ext(a, v0, a0, 4, 8); }, "ext");     named([](Assembler& a) { own_::ins(a, v0, a0, 4, 8); }, "ins");     named([](Assembler& a) { own_::seb(a, v0, a0); }, "seb");
    named([](Assembler& a) { own_::seh(a, v0, a0); }, "seh");           named([](Assembler& a) { own_::wsbh(a, v0, a0); }, "wsbh");         named([](Assembler& a) { own_::wsbw(a, v0, a0); }, "wsbw");
    named([](Assembler& a) { own_::bitrev(a, v0, a0); }, "bitrev");     named([](Assembler& a) { own_::clz(a, v0, a0); }, "clz");           named([](Assembler& a) { own_::clo(a, v0, a0); }, "clo");
    named([](Assembler& a) { own_::rotr(a, v0, a0, 3); }, "rotr");      named([](Assembler& a) { own_::rotrv(a, v0, a0, a1); }, "rotrv");   named([](Assembler& a) { a.srl(v0, a0, 3); }, "srl");
    named([](Assembler& a) { own_::max(a, v0, a0, a1); }, "max");       named([](Assembler& a) { own_::min(a, v0, a0, a1); }, "min");       named([](Assembler& a) { own_::madd(a, a0, a1); }, "madd");
    named([](Assembler& a) { own_::maddu(a, a0, a1); }, "maddu");       named([](Assembler& a) { own_::msub(a, a0, a1); }, "msub");         named([](Assembler& a) { own_::msubu(a, a0, a1); }, "msubu");

    // vmov and vmmov of every register: the last word of the decoder's text is the name of the second operand, C213 or E301. The numbers go down from there in a column, to the right in a row
    for (unsigned n = 1; n <= 4; ++n) for (unsigned reg = 0; reg < 128; ++reg) for (const bool matrix : {false, true}) {
        if (matrix && n == 1) continue;
        Bench b([&](Assembler& a, Bench&) { if (matrix) unit::vmmov(a, n, 0, reg); else unit::vmov(a, n, 0, reg); });
        const std::string text = b.at(0).text(), name = text.substr(text.size() - 4);
        const bool across = name[0] == 'R' || name[0] == 'E';
        CHECK(across || name[0] == (matrix ? 'M' : n == 1 ? 'S' : 'C'));
        for (unsigned k = 0; k < (matrix ? n : 1u); ++k) {
            const ops::vfpu::Elements e = ops::vfpu::elements(matrix ? ops::vfpu::vector_of(reg, k) : reg, n);
            for (unsigned i = 0; i < n; ++i) {
                const unsigned column = (unsigned(name[2] - '0') + (across ? i : k)) % 4, row = (unsigned(name[3] - '0') + (across ? k : i)) % 4;
                CHECK_EQ(unsigned(e.e[i]), unsigned(name[1] - '0') * 16 + column * 4 + row);
            }
        }
    }
}

TEST_CASE(texts) {
    using namespace nue::legacy::mips::test::vfpu;
    using general::a0; using general::t0; using general::sp; using general::zero;
    // Without a prefix before it the first instruction of a function asks for one; behind another that uses them there is none
    const auto second = [](const std::function<void(Assembler&)>& append, const char* wanted) {
        Bench b([&](Assembler& a, Bench&) { vzero(a, 1, S(7, 0, 0)); append(a); });
        CHECK_STR(b.text(1).c_str(), wanted);
    };
    second([](Assembler& a) { vadd(a, 3, C(1, 0), C(2, 0), C(3, 0)); }, "    ops::vfpu::put(ctx, ops::vfpu::vadd(3, ops::vfpu::get(ctx, 32, 33, 34), ops::vfpu::get(ctx, 48, 49, 50)), 16, 17, 18);\n");
    second([](Assembler& a) { vdot(a, 4, S(0, 1, 2), R(1, 0, 3), C(2, 1)); }, "    ops::vfpu::put(ctx, ops::vfpu::vdot(ops::vfpu::get(ctx, 19, 23, 27, 31), ops::vfpu::get(ctx, 36, 37, 38, 39)), 6);\n");
    second([](Assembler& a) { vscl(a, 2, C(0, 0, 2), C(0, 1), S(0, 1, 3)); }, "    ops::vfpu::put(ctx, ops::vfpu::vscl(2, ops::vfpu::get(ctx, 4, 5), ops::vfpu::get(ctx, 7), 3), 2, 3);\n");
    second([](Assembler& a) { vcmp(a, 1, GE, S(0, 0, 0), S(0, 0, 1)); }, "    ops::vfpu::vcmp(ctx, 1, 6, ops::vfpu::get(ctx, 0), ops::vfpu::get(ctx, 1));\n");
    second([](Assembler& a) { vf2iz(a, 1, S(0, 0, 0), S(0, 0, 1), 23); }, "    ops::vfpu::put(ctx, ops::vfpu::vf2i(1, 1, 23, ops::vfpu::get(ctx, 1)), 0);\n");
    second([](Assembler& a) { vcmovf(a, 2, C(0, 0), C(0, 1), 6); }, "    ops::vfpu::put(ctx, ops::vfpu::vcmov(ctx, 2, false, 6, ops::vfpu::get(ctx, 0, 1), ops::vfpu::get(ctx, 4, 5)), 0, 1);\n");
    second([](Assembler& a) { vrot(a, 2, C(0, 0), S(0, 0, 1), 0x11); }, "    ops::vfpu::put(ctx, ops::vfpu::vrot(2, ops::vfpu::get(ctx, 1), 17, 1), 0, 1);\n");
    second([](Assembler& a) { vtfm(a, 2, C(0, 0), E(1), C(2, 0)); }, "    ops::vfpu::put(ctx, ops::vfpu::vtfm(2, false, ops::vfpu::Matrix{{ops::vfpu::get(ctx, 16, 20), ops::vfpu::get(ctx, 17, 21)}}, ops::vfpu::get(ctx, 32, 33)), 0, 1);\n");
    second([](Assembler& a) { vhtfm(a, 2, C(0, 0), E(1), C(2, 0)); }, "    ops::vfpu::put(ctx, ops::vfpu::vtfm(2, true, ops::vfpu::Matrix{{ops::vfpu::get(ctx, 16, 20), ops::vfpu::get(ctx, 17, 21)}}, ops::vfpu::get(ctx, 32, 33)), 0, 1);\n");
    second([](Assembler& a) { vmidt(a, 2, M(0, 2, 2)); }, "    {\n        const auto m_ = ops::vfpu::vmidt(2);\n        ops::vfpu::put(ctx, m_.vector(0), 10, 11);\n        ops::vfpu::put(ctx, m_.vector(1), 14, 15);\n    }\n");
    second([](Assembler& a) { viim(a, S(1, 0, 0), -7); }, "    ops::vfpu::put(ctx, ops::vfpu::viim(-7), 16);\n");
    second([](Assembler& a) { vsync(a); }, "");
    expect([](Assembler& a) { vsync(a); }, "    ops::vfpu::forget_prefix(ctx);\n");
    expect([](Assembler& a) { vneg(a, 1, S(0, 0, 0), S(0, 0, 1)); }, "    ops::vfpu::put(ctx, ops::vfpu::vneg(1, ops::vfpu::get(ctx, 1), ops::vfpu::take_prefix(ctx)), 0);\n");

    // Loads and stores: the last two bits of the word are no part of the offset
    expect([](Assembler& a) { lv_s(a, S(7, 3, 3), -4, a0); }, "    ctx.v[127] = ops::vfpu::number(MIPS_LOAD_U32(lo32(ctx.r[4]) + 0xFFFFFFFCu));\n");
    expect([](Assembler& a) { sv_s(a, S(0, 1, 2), 0, sp); }, "    MIPS_RAM_STORE_U32(lo32(ctx.r[29]), ops::vfpu::bits(ctx.v[6]));\n");
    expect([](Assembler& a) { lv_q(a, R(1, 0, 2), 32, a0); }, "    ops::vfpu::put(ctx, ops::vfpu::loaded(MIPS_LOAD_U128(lo32(ctx.r[4]) + 0x20u)), 18, 22, 26, 30);\n");
    expect([](Assembler& a) { sv_q_wb(a, C(0, 2), 16, sp); }, "    MIPS_RAM_STORE_U128(lo32(ctx.r[29]) + 0x10u, ops::vfpu::quad_of(ops::vfpu::get(ctx, 8, 9, 10, 11)));\n");
    expect([](Assembler& a) { lvr_q(a, C(0, 0), 4, a0); },
           "    {\n        const uint32_t at_ = lo32(ctx.r[4]) + 0x4u;\n        ops::vfpu::put(ctx, ops::vfpu::lvr(MIPS_LOAD_U128(at_), at_), 0, 1, 2, 3);\n    }\n");
    expect([](Assembler& a) { svl_q(a, C(0, 0), 12, a0); }, "    ops::vfpu::svl(ops::vfpu::get(ctx, 0, 1, 2, 3), lo32(ctx.r[4]) + 0xCu, [&](uint32_t to_, uint32_t word_) { MIPS_STORE_U32(to_, word_); });\n");
    expect([](Assembler& a) { mtv(a, t0, S(0, 3, 0)); }, "    ctx.v[12] = ops::vfpu::number(lo32(ctx.r[8]));\n");
    expect([](Assembler& a) { mfv(a, t0, S(0, 3, 0)); }, "    set32(ctx.r[8], ops::vfpu::bits(ctx.v[12]));\n");
    expect([](Assembler& a) { mfv(a, zero, S(0, 3, 0)); }, "");
    expect([](Assembler& a) { mfvc(a, t0, 3); }, "    set32(ctx.r[8], ctx.vfpu_control[3]);\n");
    expect([](Assembler& a) { mtvc(a, t0, 8); }, "    ops::vfpu::write_control(ctx, 8, lo32(ctx.r[8]));\n");
    expect([](Assembler& a) { vsync2(a); }, "");
    expect([](Assembler& a) { vnop(a); }, "");
    expect([](Assembler& a) { general::allegrex::ext(a, t0, a0, 4, 8); }, "    set32(ctx.r[8], ops::allegrex::ext(lo32(ctx.r[4]), 4, 8));\n");
    expect([](Assembler& a) { general::allegrex::ins(a, t0, a0, 4, 8); }, "    set32(ctx.r[8], ops::allegrex::ins(lo32(ctx.r[8]), lo32(ctx.r[4]), 4, 11));\n");
    expect([](Assembler& a) { general::allegrex::rotr(a, t0, a0, 4); }, "    set32(ctx.r[8], ops::allegrex::rotr(lo32(ctx.r[4]), 4));\n");

    Bench b([](Assembler& a, Bench&) { bvtl(a, 5, a.bound()); });
    std::string condition;
    Unit u(b.program, b.config, b.analysis, 0, condition, b.problems);
    CHECK(condition_vfpu(u, b.at(0), &condition));
    CHECK_STR(condition.c_str(), "(ctx.vfpu_control[3] >> 5 & 1) != 0");
}

// ---- prefixes. 0xF00E4 negates, 0x00FE4 takes the absolute value
static constexpr uint32_t kNegate = 0xF00E4, kAbsolute = 0x00FE4;
static bool folds(Bench& b, uint32_t n) {                                                // vpfx* at place n writes nothing
    const std::string text = b.text(n);
    if (!text.empty()) CHECK(text.find("ctx.vfpu_control[") != std::string::npos);
    return text.empty();
}
static std::string last_argument(Bench& b, uint32_t n) {                                 // of the vmov.s at place n: the prefix
    const std::string text = b.text(n), before = "ops::vfpu::vmov(1, ops::vfpu::get(ctx, 1)";
    const size_t at = text.find(before);
    CHECK(at != std::string::npos);
    const size_t from = at + before.size(), to = text.find("), 0);", from);
    return text.substr(from, to - from);
}
static void user(Assembler& a) { unit::vmov(a, 1, 0, 0x20); }                            // vmov.s S000, S001

TEST_CASE(prefixes_that_are_folded) {
    using general::t0; using general::zero;
    {
        Bench b([](Assembler& a, Bench&) { user(a); unit::vpfxs(a, kNegate); user(a); user(a); });
        CHECK_STR(last_argument(b, 0).c_str(), ", ops::vfpu::take_prefix(ctx)");           // the beginning of the function: who knows
        CHECK(folds(b, 1));
        CHECK_STR(last_argument(b, 2).c_str(), ", ops::vfpu::Prefix{0xF00E4u, 0xE4u, 0x0u}");
        CHECK_STR(last_argument(b, 3).c_str(), "");
    }
    {                                                                                     // all three, with instructions between that have nothing to do with it; and of two of a kind the last
        Bench b([](Assembler& a, Bench&) {
            user(a);
            unit::vpfxs(a, kAbsolute);
            unit::vpfxd(a, 0x103);
            a.addu(t0, t0, t0);
            unit::vpfxs(a, kNegate);
            unit::lv_q(a, 4, 0, t0);
            unit::vnop(a);
            unit::mtvc(a, t0, 3);
            unit::vpfxt(a, 0x1);
            user(a);
        });
        for (const uint32_t n : {1u, 2u, 4u, 8u}) CHECK(folds(b, n));
        CHECK_STR(last_argument(b, 9).c_str(), ", ops::vfpu::Prefix{0xF00E4u, 0x1u, 0x103u}");
    }
    {                                                                                     // used up by an instruction that has no use for it
        Bench b([](Assembler& a, Bench&) { unit::vpfxs(a, kNegate); unit::vflush(a); user(a); });
        CHECK(folds(b, 0));
        CHECK_STR(last_argument(b, 2).c_str(), "");
    }
    {                                                                                     // in the slot of a branch that is not a likely one everything is as before it
        Bench b([](Assembler& a, Bench&) { auto l = a.label(); user(a); a.beq(t0, zero, l); user(a); user(a); a.bind(l); user(a); });
        CHECK_STR(last_argument(b, 2).c_str(), "");
        CHECK_STR(last_argument(b, 3).c_str(), "");
    }
}

TEST_CASE(prefixes_that_wait) {
    using general::t0; using general::zero;
    {                                                                                     // a label between the two
        Bench b([](Assembler& a, Bench& bench) { user(a); unit::vpfxs(a, kNegate); bench.label(a.bound()); user(a); user(a); });
        CHECK(!folds(b, 1));
        CHECK_STR(last_argument(b, 2).c_str(), ", ops::vfpu::take_prefix(ctx)");
        CHECK_STR(last_argument(b, 3).c_str(), "");
    }
    {                                                                                     // one of them before the label, one behind it
        Bench b([](Assembler& a, Bench& bench) { user(a); unit::vpfxs(a, kNegate); bench.label(a.bound()); unit::vpfxd(a, 0x100); user(a); });
        CHECK(!folds(b, 1));
        CHECK(folds(b, 2));
        CHECK_STR(last_argument(b, 3).c_str(), ", ops::vfpu::take_prefix(ctx, 4, 0xE4u, 0xE4u, 0x100u)");
    }
    {                                                                                     // a hook between them may look
        Bench b([](Assembler& a, Bench& bench) { user(a); unit::vpfxs(a, kNegate); bench.config.hooks[a.here()] = "look(ctx);"; user(a); });
        CHECK(!folds(b, 1));
        CHECK_STR(last_argument(b, 2).c_str(), ", ops::vfpu::take_prefix(ctx)");
    }
    {                                                                                     // the user is in the slot of a jump: its value is known, but it was written
        Bench b([](Assembler& a, Bench&) { auto l = a.label(); user(a); unit::vpfxs(a, kNegate); a.beq(t0, zero, l); user(a); user(a); a.bind(l); user(a); });
        CHECK(!folds(b, 1));
        CHECK_STR(last_argument(b, 3).c_str(), ", ops::vfpu::take_prefix(ctx, 7, 0xF00E4u, 0xE4u, 0x0u)");
        CHECK_STR(last_argument(b, 4).c_str(), "");
    }
    {                                                                                     // the prefix is in the slot. Behind a branch that was not taken it is known too, behind a likely one it was not even set
        for (const bool likely : {false, true}) {
            Bench b([&](Assembler& a, Bench&) { auto l = a.label(); user(a); likely ? a.beql(t0, zero, l) : a.beq(t0, zero, l); unit::vpfxs(a, kNegate); user(a); a.bind(l); user(a); });
            CHECK(!folds(b, 2));
            CHECK_STR(last_argument(b, 3).c_str(), likely ? ", ops::vfpu::take_prefix(ctx)" : ", ops::vfpu::take_prefix(ctx, 7, 0xF00E4u, 0xE4u, 0x0u)");
        }
    }
    // Whoever may look at the control registers or change them: a call, the host, moves that name them
    const std::function<void(Assembler&)> others[] = {
        [](Assembler& a) { a.syscall(1); }, [](Assembler& a) { a.break_(1); }, [](Assembler& a) { a.add(t0, t0, t0); }, [](Assembler& a) { unit::mfvc(a, t0, 0); }, [](Assembler& a) { unit::mtvc(a, t0, 2); },
        [](Assembler& a) { unit::vmfvc(a, 9, 1); }, [](Assembler& a) { unit::vmtvc(a, 1, 9); }, [](Assembler& a) { a.jal(kStart + 0x1000); a.nop(); }, [](Assembler& a) { a.jalr(t0); a.nop(); }};
    for (const auto& other : others) {
        uint32_t last = 0;
        Bench b([&](Assembler& a, Bench&) { user(a); unit::vpfxs(a, kNegate); other(a); last = (a.here() - kStart) / 4; user(a); });
        CHECK(!folds(b, 1));
        CHECK_STR(last_argument(b, last).c_str(), ", ops::vfpu::take_prefix(ctx)");
    }
    // and those that name other registers do not matter
    for (const auto& other : {std::function<void(Assembler&)>([](Assembler& a) { unit::mfvc(a, t0, 3); }), std::function<void(Assembler&)>([](Assembler& a) { unit::vmtvc(a, 8, 9); }), std::function<void(Assembler&)>([](Assembler& a) { unit::vsync2(a); })}) {
        Bench b([&](Assembler& a, Bench&) { user(a); unit::vpfxs(a, kNegate); other(a); user(a); });
        CHECK(folds(b, 1));
        CHECK_STR(last_argument(b, 3).c_str(), ", ops::vfpu::Prefix{0xF00E4u, 0xE4u, 0x0u}");
    }
    {                                                                                     // the end of the function: the next one finds it
        Bench b([](Assembler& a, Bench&) { user(a); unit::vpfxs(a, kNegate); });
        CHECK(!folds(b, 1));
    }
}

// Straight code at random: the prefix that an instruction is given is what a walk from the front finds, and what was folded is never asked for in the control registers.
TEST_CASE(both_sides_agree) {
    using general::t0;
    uint32_t state = 12345;
    const auto below = [&](uint32_t n) { state = state * 1664525u + 1013904223u; return (state >> 16) % n; };
    for (unsigned round = 0; round < 300; ++round) {
        std::vector<int> kinds;                                                            // 0 to 2: vpfx*, 3: a user, 4: something else, 5: a label and something else, 6: mfvc of a prefix
        std::vector<uint32_t> values;
        Bench b([&](Assembler& a, Bench& bench) {
            for (unsigned k = 0; k < 24; ++k) {
                const uint32_t v = below(0x1000);
                kinds.push_back(int(below(7)));
                values.push_back(v);
                switch (kinds.back()) {
                case 0: unit::vpfxs(a, v); break;
                case 1: unit::vpfxt(a, v); break;
                case 2: unit::vpfxd(a, v); break;
                case 3: user(a); break;
                case 5: bench.label(a.bound()); a.addu(t0, t0, t0); break;
                case 6: unit::mfvc(a, t0, below(3)); break;
                default: a.addu(t0, t0, t0); break;
                }
            }
        });
        // The machine: what is in the control registers by the text, and what should be in force
        uint32_t held[3] = {0xE4, 0xE4, 0}, wanted[3] = {0xE4, 0xE4, 0};
        for (uint32_t n = 0; n < 24; ++n) {
            const int kind = kinds[n];
            if (kind < 3) {
                wanted[kind] = values[n];
                if (!folds(b, n)) held[kind] = values[n];
            } else if (kind == 3) {
                const std::string argument = last_argument(b, n);
                uint32_t got[3] = {0xE4, 0xE4, 0};
                unsigned known = 7, s = 0xE4, t = 0xE4, d = 0;
                if (argument.find("take_prefix(ctx)") != std::string::npos) known = 0;
                else if (argument.find("take_prefix") != std::string::npos) std::sscanf(argument.c_str(), ", ops::vfpu::take_prefix(ctx, %u, 0x%Xu, 0x%Xu, 0x%Xu)", &known, &s, &t, &d);
                else if (!argument.empty()) std::sscanf(argument.c_str(), ", ops::vfpu::Prefix{0x%Xu, 0x%Xu, 0x%Xu}", &s, &t, &d);
                const uint32_t written[3] = {s, t, d};
                for (unsigned k = 0; k < 3; ++k) got[k] = known >> k & 1 ? written[k] : held[k];
                const bool takes = argument.find("take_prefix") != std::string::npos;
                for (unsigned k = 0; k < 3; ++k) {
                    CHECK_EQ(got[k], wanted[k]);
                    if (takes) held[k] = k < 2 ? 0xE4 : 0;
                    wanted[k] = k < 2 ? 0xE4 : 0;
                    CHECK_EQ(held[k], wanted[k]);                                          // nothing is left behind, or the next one would find it
                }
            } else if (kind == 6) {
                for (unsigned k = 0; k < 3; ++k) CHECK_EQ(held[k], wanted[k]);              // who looks sees what is in force
            }
        }
    }
}

// A function that sets a rounding mode has the operations of the unit in another one
TEST_CASE(rounding) {
    using general::t0;
    Bench b([](Assembler& a, Bench&) { unit::vzero(a, 1, 0); unit::vadd(a, 1, 0, 1, 2); unit::vdot(a, 2, 0, 1, 2); unit::vmscl(a, 2, 0, 4, 8); a.ctc1(t0, 31); });
    CHECK(b.text(1).find("{ const ops::vfpu::Nearest nearest_(ctx); ops::vfpu::put(") != std::string::npos);
    CHECK(b.text(2).find("Nearest") == std::string::npos);                                 // in whole numbers
    CHECK(b.text(3).find("    const ops::vfpu::Nearest nearest_(ctx);\n") != std::string::npos);
    Bench none([](Assembler& a, Bench&) { unit::vadd(a, 1, 0, 1, 2); a.ctc1(t0, 25); a.cfc1(t0, 31); });
    CHECK(none.text(0).find("Nearest") == std::string::npos);
}

TEST_MAIN_BEGIN
RUN(no_word_is_left);
RUN(names);
RUN(texts);
RUN(prefixes_that_are_folded);
RUN(prefixes_that_wait);
RUN(both_sides_agree);
RUN(rounding);
TEST_MAIN_END
