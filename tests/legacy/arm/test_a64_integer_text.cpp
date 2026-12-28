// The text that the 64-bit emitter writes: addresses and numbers that it follows, what it refuses and how it says so, and that a function pays for resume points only when
// it has some. What the text does when it runs is the business of the guests in a64/.
#include "a64/emit/writer.hpp"
#include "a64_asm.hpp"
#include "nue_test.h"

#include <functional>

using namespace arm_test;
using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;
using a64::Way;

static constexpr uint32_t kCode = 0x1000, kConstant = 0x3010, kPointer = 0x3020, kVariable = 0x4010;

// One function at kCode, and what the emitter made of it.
struct Tool {
    Unit unit;
    A64Asm a{kCode};
    a64::Analysis analysis;
    a64::CodeFunction& f = analysis.functions[kCode];

    std::string emit(const std::function<void()>& code, bool with_facts = true) {
        a.place("constant", kConstant);
        a.place("pointer", kPointer);
        a.place("variable", kVariable);
        code();
        f.offset = kCode;
        f.size = a.here() - kCode;
        f.name = "f";
        Program& p = unit.program;
        p.name = "p";
        p.isa = Isa::A64;
        p.relocatable = true;
        std::vector<uint8_t> bytes(kCode);
        const std::vector<uint8_t> words = a.finish();
        bytes.insert(bytes.end(), words.begin(), words.end());
        p.segments = {{".text", 0, 0x3000, true, false, bytes}, {".rodata", 0x3000, 0x1000, false, false, std::vector<uint8_t>(0x1000, 0x5A)}, {".data", 0x4000, 0x1000, false, true, std::vector<uint8_t>(0x1000, 0x5A)}};
        p.pointers = {{kPointer, kCode}};
        unit.options.comments = false;
        const a64::Image image(p);
        const a64::Facts facts(p);
        a64::emit(unit, image, analysis, f, with_facts ? &facts : nullptr);
        return unit.code[kCode];
    }
};
static std::string text_of(const std::function<void(A64Asm&)>& code, bool with_facts = true) { Tool t; return t.emit([&] { code(t.a); t.f.ways[t.a.here()] = Way::Return; t.a.ret(); }, with_facts); }
static bool has(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }
static uint32_t count(const std::string& text, const std::string& what) { uint32_t n = 0; for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n; return n; }
#define HAS(text, what) do { CHECK(has(text, what)); if (!has(text, what)) std::printf("  \"%s\" is not in\n%s", what, (text).c_str()); } while (0)
#define HAS_NOT(text, what) do { CHECK(!has(text, what)); if (has(text, what)) std::printf("  \"%s\" is in\n%s", what, (text).c_str()); } while (0)

TEST_CASE(shape) {
    const std::string t = text_of([](A64Asm& a) { a.add_reg(0, 1, 2); });
    CHECK_STR(t.c_str(), "A64_FUNC(f) {\n    {\n        c.x[0] = c.x[1] + c.x[2];\n    }\n    {\n        return;\n    }\n}\n");
}
TEST_CASE(addresses) {
    // The page, something between, the rest: one address.
    std::string t = text_of([](A64Asm& a) { a.adrp(8, "variable"); a.movz(1, 7); a.add_page(8, 8, "variable"); a.ldr(0, 8, 8); a.str(1, 8, 16); });
    HAS(t, "c.x[8] = A64_IMAGE(p, 0x4010ull);");
    HAS(t, "c.x[0] = A64_LOAD64(A64_IMAGE(p, 0x4018ull));");
    HAS(t, "A64_STORE64(A64_IMAGE(p, 0x4020ull), c.x[1]);");
    // A label between them, or a call: what a register holds there is not known.
    t = text_of([](A64Asm& a) { a.adrp(8, "variable"); a.cbz(0, "here"); a.nop(); a.label("here"); a.ldr_page(0, 8, "variable"); });
    HAS(t, "A64_LOAD64(c.x[8] + 16)");
    t = text_of([](A64Asm& a) { a.adrp(8, "variable"); a.blr(3); a.ldr_page(0, 8, "variable"); });
    HAS(t, "A64_LOAD64(c.x[8] + 16)");
    t = text_of([](A64Asm& a) { a.adrp(8, "variable"); a.svc(3); a.ldr_page(0, 8, "variable"); });
    HAS(t, "A64_LOAD64(c.x[8] + 16)");
    // The register is written by something else.
    t = text_of([](A64Asm& a) { a.adrp(8, "variable"); a.ldr(8, 1); a.ldr_page(0, 8, "variable"); });
    HAS(t, "A64_LOAD64(c.x[8] + 16)");
    // A base that moves on: ldr x0, [x8], #8 twice.
    t = text_of([](A64Asm& a) { a.adrp(8, "variable"); a.word(0xF8408500); a.word(0xF8408500); });
    HAS(t, "A64_LOAD64(A64_IMAGE(p, 0x4000ull))");
    HAS(t, "A64_LOAD64(A64_IMAGE(p, 0x4008ull))");
    HAS(t, "c.x[8] = A64_IMAGE(p, 0x4010ull);");
}
TEST_CASE(numbers) {
    std::string t = text_of([](A64Asm& a) { a.movz(1, 0x1234); a.movk(1, 0x5678, 1); a.movk(1, 0x9ABC, 3); a.mov(2, 1); });
    HAS(t, "c.x[1] = 0x9ABC000056781234ull;");
    HAS(t, "c.x[2] = 0x9ABC000056781234ull;");
    HAS_NOT(t, "&");
    t = text_of([](A64Asm& a) { a.word(0x12800001); a.word(0x72A00001); });                          // mov w1, #-1; movk w1, #0, lsl 16
    HAS(t, "c.x[1] = 0xFFFFFFFFull;");
    HAS(t, "c.x[1] = 0xFFFFull;");
    t = text_of([](A64Asm& a) { a.movk(1, 5, 2); });
    HAS(t, "(c.x[1] & 0xFFFF0000FFFFFFFFull) | 0x500000000ull");
}
TEST_CASE(constants) {
    const auto load = [](const char* from) { return [=](A64Asm& a) { a.adrp(8, from); a.ldr_page(0, 8, from); }; };
    HAS(text_of(load("constant")), "c.x[0] = 0x5A5A5A5A5A5A5A5Aull;");
    HAS(text_of(load("constant"), false), "A64_LOAD64(A64_IMAGE(p, 0x3010ull))");                     // without facts nobody says that it stays
    HAS(text_of(load("pointer")), "A64_LOAD64(A64_IMAGE(p, 0x3020ull))");                             // the loader writes it
    HAS(text_of(load("variable")), "A64_LOAD64(A64_IMAGE(p, 0x4010ull))");
    // Beside the pointer, and over its edge.
    HAS(text_of([](A64Asm& a) { a.adrp(8, "pointer"); a.add_page(8, 8, "pointer"); a.word(0xF8408100); }), "c.x[0] = 0x5A5A5A5A5A5A5A5Aull;");       // ldur x0, [x8, #8]
    HAS(text_of([](A64Asm& a) { a.adrp(8, "pointer"); a.add_page(8, 8, "pointer"); a.word(0xF8407100); }), "A64_LOAD64(A64_IMAGE(p, 0x3027ull))");    // #7
    HAS(text_of([](A64Asm& a) { a.adrp(8, "pointer"); a.add_page(8, 8, "pointer"); a.word(0xF85F8100); }), "c.x[0] = 0x5A5A5A5A5A5A5A5Aull;");       // #-8
    HAS(text_of([](A64Asm& a) { a.adrp(8, "pointer"); a.add_page(8, 8, "pointer"); a.word(0xF85F9100); }), "A64_LOAD64(A64_IMAGE(p, 0x3019ull))");    // #-7
    // ldrsb w0, ldr q0, ldr s0 of the constant.
    HAS(text_of([](A64Asm& a) { a.adrp(8, "constant"); a.word(0x39C04100); }), "c.x[0] = 0x5Aull;");
    HAS(text_of([](A64Asm& a) { a.adrp(8, "constant"); a.word(0x3DC00500); }), "c.v[0] = a64_pair(uint64_t(0x5A5A5A5A5A5A5A5Aull), uint64_t(0x5A5A5A5A5A5A5A5Aull));");
    HAS(text_of([](A64Asm& a) { a.adrp(8, "constant"); a.word(0xBD401100); }), "c.v[0] = 0x5A5A5A5Aull;");
}

static void refused(uint32_t word, const char* why) {
    Tool t;
    const std::string text = t.emit([&] { t.a.word(word); t.f.ways[t.a.here()] = Way::Return; t.a.ret(); });
    char at[32];
    std::snprintf(at, sizeof at, "1000 %08x", word);
    CHECK_EQ(t.unit.problems.size(), 1u);
    if (t.unit.problems.empty()) { std::printf("  %08x was translated:\n%s", word, text.c_str()); return; }
    HAS(t.unit.problems[0], at);
    HAS(t.unit.problems[0], why);
    HAS(text, "A64_STOP(Unimplemented, A64_IMAGE(p, 0x1000ull)");
}
TEST_CASE(refusals) {
    refused(0xF8408421, "the base is written back and is the register that moves");                   // ldr x1, [x1], #8
    refused(0xF81F8C21, "the base is written back and is the register that moves");                   // str x1, [x1, #-8]!
    refused(0xA8C10821, "the base is written back and is one of the registers that move");            // ldp x1, x2, [x1], #16
    refused(0xA9BF0422, "the base is written back and is one of the registers that move");            // stp x2, x1, [x1, #-16]!
    refused(0xA9400421, "both halves of the pair go to one register");                                // ldp x1, x1, [x1]
    refused(0xAD400421, "both halves of the pair go to one register");                                // ldp q1, q1, [x1]
    refused(0xC8017C22, "the register for the result is also the address or the value");              // stxr w1, x2, [x1]
    refused(0xC8027C22, "the register for the result is also the address or the value");              // stxr w2, x2, [x1]
}
TEST_CASE(unknown_words) {
    Tool t;
    std::string text = t.emit([&] { t.a.word(0xC4001234); });
    CHECK_EQ(t.unit.problems.size(), 1u);
    if (!t.unit.problems.empty()) CHECK_STR(t.unit.problems[0].c_str(), "f: no instruction at 1000 (C4001234)");
    HAS(text, "A64_STOP(Undefined, A64_IMAGE(p, 0x1000ull), 0xC4001234u);");
    Tool behind;                                                                                      // behind a call: the callee does not come back, or stops here
    text = behind.emit([&] { behind.a.blr(1); behind.a.word(0xC4001234); });
    CHECK(behind.unit.problems.empty() && behind.unit.notes.size() == 1);
    HAS(text, "A64_STOP(Undefined, A64_IMAGE(p, 0x1004ull), 0xC4001234u);");
    Tool unreached;                                                                                   // data behind the last instruction is nobody's business but the notes'
    text = unreached.emit([&] { unreached.f.ways[kCode] = Way::Return; unreached.a.ret(); unreached.a.word(0xC4001234); unreached.a.nop(); });
    CHECK(unreached.unit.problems.empty() && unreached.unit.notes.size() == 1);
    HAS_NOT(text, "A64_STOP");
}
TEST_CASE(resume_points) {
    HAS_NOT(text_of([](A64Asm& a) { a.stp_pre(29, 30, 31, -16); a.blr(1); a.ldp_post(29, 30, 31, 16); }), "try");
    Tool t;
    const std::string text = t.emit([&] {
        t.a.stp_pre(29, 30, 31, -16);
        t.a.blr(1);
        t.a.label("back");
        t.f.resumes.insert(t.a.here());
        t.a.ldp_post(29, 30, 31, 16);
        t.f.ways[t.a.here()] = Way::Jump;
        t.a.br(3);
    });
    HAS(text, "case 0x1008: goto L_1008;");
    HAS(text, "catch (const A64Resume& r)");
    HAS(text, "if (c.x[31] < entry) continue;");
    HAS(text, "go = c.x[3];");
    CHECK_EQ(count(text, "A64_JUMP("), 1u);                                                           // outside the block
    CHECK(text.find("A64_JUMP(") > text.find("catch"));
    CHECK(t.unit.resumes.size() == 1 && t.unit.resumes[0].offset == 0x1008 && t.unit.resumes[0].function == kCode);
}
TEST_CASE(system_words) {
    HAS(text_of([](A64Asm& a) { a.word(0xD5033BBF); }), "__atomic_thread_fence(__ATOMIC_SEQ_CST);");   // dmb ish, ishld, ishst; isb
    HAS(text_of([](A64Asm& a) { a.word(0xD50339BF); }), "__atomic_thread_fence(__ATOMIC_ACQUIRE);");
    HAS(text_of([](A64Asm& a) { a.word(0xD5033ABF); }), "__atomic_thread_fence(__ATOMIC_RELEASE);");
    HAS(text_of([](A64Asm& a) { a.word(0xD5033FDF); }), "__atomic_signal_fence(__ATOMIC_SEQ_CST);");
    HAS(text_of([](A64Asm& a) { a.word(0xF8200041); }), "a64_fetch_add<uint64_t, __ATOMIC_RELAXED>(c.x[2], uint64_t(c.x[0]))");     // ldadd x0, x1, [x2]
    HAS(text_of([](A64Asm& a) { a.word(0x885FFC41); }), "a64_load_exclusive<uint32_t, __ATOMIC_SEQ_CST>(c, c.x[2])");                             // ldaxr w1, [x2]
    HAS(text_of([](A64Asm& a) { a.word(0x885F7C41); }), "a64_load_exclusive<uint32_t, __ATOMIC_RELAXED>(c, c.x[2])");                             // ldxr
}

TEST_MAIN_BEGIN
RUN(shape);
RUN(addresses);
RUN(numbers);
RUN(constants);
RUN(refusals);
RUN(unknown_words);
RUN(resume_points);
RUN(system_words);
TEST_MAIN_END
