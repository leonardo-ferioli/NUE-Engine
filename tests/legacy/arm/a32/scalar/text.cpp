// The text that the emitter writes: flags only where somebody reads them, comparisons inside conditions, literals as constants, time, landings, code that is loaded
// anywhere. What the text does is the business of the guests; this is about what is not to be in it.
#include "a32/emit/writer.hpp"
#include "cases.hpp"
#include "nue_test.h"
#include "tool/unit.hpp"

#include <functional>
#include <set>

using namespace scalar;
using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;

struct Tool {
    Unit unit;
    std::map<std::string, uint32_t> keys;
    // Each function: its name and its code; "t:" before the name makes it Thumb.
    void add(A32Asm& a, const std::string& name, const std::function<void()>& code) {
        const bool thumb = name.rfind("t:", 0) == 0;
        a.align(4);
        const std::string label = thumb ? name.substr(2) : name;
        a.label(label);
        keys[label] = a.here() | uint32_t(thumb);
        unit.program.functions.push_back({keys[label], 0, label, false});
        code();
    }
    void run(A32Asm& a, uint32_t base, Isa isa = Isa::V4T) {
        Segment s;
        s.name = "text";
        s.address = base;
        s.execute = true;
        s.bytes = a.finish();
        s.size = s.bytes.size();
        unit.program.name = "p";
        unit.program.isa = isa;
        unit.program.segments.push_back(std::move(s));
        unit.options.comments = false;
        a32::translate(unit);
        for (const std::string& p : unit.problems) std::printf("  problem: %s\n", p.c_str());
    }
    const std::string& text(const std::string& name) { return unit.code[keys.at(name)]; }
    bool has(const std::string& name, const std::string& what) { return text(name).find(what) != std::string::npos; }
    bool row(uint32_t key) const { for (const Entry& e : unit.entries) if (e.key == key) return true; return false; }
};
static size_t count(const std::string& text, const std::string& what) { size_t n = 0; for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n; return n; }

TEST_CASE(flags) {
    Tool t;
    A32Asm a(0x1000);
    t.add(a, "twice", [&] { a.cmp(0, imm(1)); a.cmp(0, imm(2)); a.bx(14); });                       // the first comparison is nothing
    t.add(a, "branch", [&] { a.cmp(0, imm(5)); a.b("branch_end", CC); a.mov(0, imm(1)); a.label("branch_end"); a.cmp(1, reg(1)); a.bx(14); });
    t.add(a, "loop", [&] { a.label("again"); a.subs(0, 0, imm(1)); a.b("again", NE); a.cmp(1, reg(1)); a.bx(14); });
    t.add(a, "two_readers", [&] { a.cmp(0, reg(1)); a.mov(2, imm(1), LT); a.mov(2, imm(0), GE); a.cmp(1, reg(1)); a.bx(14); });
    t.add(a, "carry_only", [&] { a.dp(ADD, 0, 0, reg(2), true); a.dp(ADC, 1, 1, reg(3)); a.cmp(1, reg(1)); a.bx(14); });
    t.run(a, 0x1000);
    CHECK_EQ(t.unit.problems.size(), 0u);
    CHECK_EQ(count(t.text("twice"), "a32_add"), 1u);
    CHECK(!t.has("twice", "0x1u"));
    CHECK(t.has("branch", "if (c.r[0] < 0x5u) {"));
    CHECK_EQ(count(t.text("branch"), "c.c = "), 1u);
    CHECK(t.has("loop", "if (c.r[0] != 0u) {") && t.has("loop", "c.r[0] = c.r[0] - 0x1u;"));
    CHECK(t.has("two_readers", "if (c.n != c.v) {") && !t.has("two_readers", "int32_t(c.r[0]) <"));
    CHECK_EQ(count(t.text("two_readers"), "c.z = "), 1u);                                            // of the last comparison: nobody asked the first one
    CHECK_EQ(count(t.text("carry_only"), "c.v = "), 1u);
    CHECK_EQ(count(t.text("carry_only"), "c.c = "), 2u);
}
TEST_CASE(flags_after_a_return) {
    Tool t;
    A32Asm a(0x1000);
    const auto calls = [&](const char* name, const std::string& callee, bool reads) {
        t.add(a, name, [&a, callee, reads] {
            a.push(0x4000);
            a.bl(callee);
            if (reads) a.mov(0, imm(1), EQ);
            a.cmp(0, imm(0));
            a.pop(0x4000);
            a.bx(14);
        });
    };
    calls("main", "quiet", false);
    calls("asks", "asked", true);
    calls("over", "answers", false);
    calls("again", "pointed_at", false);
    const auto adds = [&] { a.t_add(0, 1); a.t_bx(14); };                                              // Thumb: the addition cannot help setting flags
    t.add(a, "quiet", [&] { a.dp(ADD, 0, 0, imm(1), true); a.mov(1, imm(1), MI); a.bx(14); });
    t.add(a, "asked", [&] { a.dp(ADD, 0, 0, imm(1), true); a.mov(1, imm(1), MI); a.bx(14); });
    t.add(a, "answers", [&] { a.cmp(0, reg(1)); a.bx(14); });
    t.add(a, "pointed_at", [&] { a.dp(ADD, 0, 0, imm(1), true); a.mov(1, imm(1), MI); a.bx(14); });
    t.add(a, "t:nobody_calls", adds);
    a.align(4);
    a.word_of("pointed_at");
    t.run(a, 0x1000);
    CHECK_EQ(t.unit.problems.size(), 0u);
    CHECK_EQ(count(t.text("quiet"), "c.n = ") + count(t.text("quiet"), "c.z = ") + count(t.text("quiet"), "c.c = ") + count(t.text("quiet"), "c.v = "), 0u);
    CHECK(t.has("quiet", "if (int32_t(c.r[0]) < 0) {"));
    CHECK(t.has("asked", "c.z = ") && !t.has("asked", "c.v = "));                                     // the caller asks for Z
    for (const char* name : {"answers", "pointed_at", "nobody_calls"}) CHECK(t.has(name, "c.n = ") && t.has(name, "c.z = ") && t.has(name, "c.c = ") && t.has(name, "c.v = "));
}
TEST_CASE(literals) {
    Tool t;
    A32Asm a(0x1000);
    t.add(a, "f", [&] { a.ldr_value(0, 0x12345678); a.mem(Mem::LDRB, 1, 15, 0); a.bx(14); a.pool(); });
    t.unit.options.extents = true;
    t.run(a, 0x1000);
    CHECK(t.has("f", "c.r[0] = 0x12345678u;") && t.has("f", "c.r[1] = 0x78u;") && !t.has("f", "A32_LDR"));
    CHECK_EQ(t.unit.extents.size(), 1u);
    CHECK(t.unit.extents[0].address == 0x1000 && t.unit.extents[0].size == 16);                        // the literal belongs to the function
    CHECK_EQ(t.unit.extents[0].crc, crc32(t.unit.program.segments[0].bytes.data(), 16));

    Tool w;                                                                                            // memory that somebody writes is read when the guest gets there
    A32Asm b(0x1000);
    w.add(b, "f", [&] { b.ldr_value(0, 0x12345678); b.bx(14); b.pool(); });
    w.unit.program.segments.push_back({"writable", 0x1000, 12, true, true, b.finish(), kNowhere});
    w.unit.program.name = "p";
    w.unit.program.isa = Isa::V4T;
    a32::translate(w.unit);
    CHECK(w.has("f", "c.r[0] = A32_LDR(0x1008u);"));
}
TEST_CASE(time_passes) {
    Tool t;
    A32Asm a(0x08000000);
    // Two blocks. The first: 3 instructions of one fetch, a load, the comparison and the branch. The second, with the label: an addition, the return
    t.add(a, "t:f", [&] {
        a.t_mov(0, 1);                                                                                 // S = 2
        a.t_ldr(1, 1);                                                                                 // S + N of data + I = 2 + 7 + 1
        a.t_cmp(1, 0);                                                                                 // 2, together with the branch
        a.t_b("f_end", EQ);                                                                            // 2, and 2 + 4 more when it is taken
        a.t_mov(2, 0);                                                                                 // 2: the next instruction can be reached from elsewhere
        a.label("f_end");
        a.t_add(0, 1);                                                                                 // 2
        a.t_bx(14);                                                                                    // 2 S + N = 2 * 2 + 4
    });
    t.unit.options.safe_points = SafePoints::Blocks;
    t.unit.options.cycles = {{"thumb_s", 9}, {"thumb_s_08", 2}, {"thumb_n_08", 4}, {"word_n", 7}};
    t.run(a, 0x08000000);
    CHECK_EQ(t.unit.problems.size(), 0u);
    CHECK(t.has("f", "A32_POLL(16, 0x8000005u);"));
    CHECK(t.has("f", "if (c.r[1] == 0x0u) {\n        A32_SPEND(6);\n"));
    CHECK(t.has("f", "A32_POLL(2, 0x800000Bu);\nL_0800000A: ;"));
    CHECK(t.has("f", "A32_POLL(10, 0x800000Du);"));
    CHECK_EQ(count(t.text("f"), "A32_POLL"), 3u);

    Tool io;                                                                                           // registers of the console end a block, memory does not
    A32Asm b(0x08000000);
    io.add(b, "f", [&] {
        b.mov(0, imm(0x04000000));
        b.ldr(1, 0, 4);
        b.mov(3, imm(0x03000000));
        b.str(1, 3, 0);
        b.mem(Mem::STRH, 1, 0, 2, At::Post);
        b.ldr(2, 2, 0);                                                                                // r2 is the caller's: only the second level ends a block here
        b.bx(14);
    });
    io.unit.options.safe_points = SafePoints::Blocks;
    io.unit.options.cycles = {{"io_ends_block", 1}, {"no_such_cost", 1}};
    io.run(b, 0x08000000);
    CHECK_EQ(io.unit.problems.size(), 1u);                                                             // the name that nothing has
    CHECK_EQ(count(io.text("f"), "A32_POLL"), 3u);
    CHECK(io.has("f", "A32_POLL(4, 0x8000004u);") && io.has("f", "A32_POLL(5, 0x8000010u);"));
    Tool more = io;
    more.unit.options.cycles = {{"io_ends_block", 2}};
    a32::translate(more.unit);
    CHECK_EQ(count(more.text("f"), "A32_POLL"), 4u);
}
TEST_CASE(landings) {
    Tool t;
    A32Asm a(0x1000);
    t.add(a, "f", [&] { a.push(0x4000); a.bl("g"); a.svc(0); a.pop(0x8000); });
    t.add(a, "g", [&] { a.bx(14); });
    t.unit.options.landings = Landings::All;
    t.unit.options.extents = true;
    t.run(a, 0x1000);
    CHECK(t.has("f", "switch (c.r[15]) {") && t.has("f", "case 0x1008u: goto L_00001008;") && t.has("f", "case 0x100Cu: goto L_0000100C;"));
    CHECK(t.row(0x1000) && t.row(0x1008) && t.row(0x100C) && t.row(0x1010));
    CHECK_EQ(t.unit.extents.size(), t.unit.entries.size());
    Tool blocks = t;
    blocks.unit.entries.clear();
    blocks.unit.extents.clear();
    blocks.unit.options.safe_points = SafePoints::Blocks;
    a32::translate(blocks.unit);
    CHECK(blocks.row(0x1004) && blocks.has("f", "R_00001004: ;") && blocks.has("f", "case 0x1004u: goto R_00001004;"));       // where the poll before the call is
}
TEST_CASE(loaded_anywhere) {
    Tool t;
    A32Asm a(0x100);
    t.add(a, "f", [&] {
        a.push(0x4000);
        a.bl("g");
        a.adr(0, "g");
        a.ldr_lit(1, "pointer");
        a.ldr_lit(2, "import");
        a.ldr_lit(3, "number");
        a.pop(0x8000);
        a.label("pointer");
        a.word(0);
        a.label("import");
        a.word(0);
        a.label("number");
        a.word(77);
    });
    t.add(a, "g", [&] { a.bx(14); });
    t.unit.program.relocatable = true;
    t.unit.program.pointers = {{a.address("pointer"), a.address("g")}};
    t.unit.program.imports = {{a.address("import"), "", "somebody", false, false}};
    t.unit.options.landings = Landings::All;
    t.run(a, 0x100, Isa::V6K);
    CHECK_EQ(t.unit.problems.size(), 0u);
    CHECK(t.has("f", "(p_base + 0x128u), (p_base + 0x108u));"));                                      // the call: to g, back to the instruction after it
    CHECK(t.has("f", "c.r[0] = (p_base + 0x128u);") && t.has("f", "c.r[1] = (p_base + 0x128u);"));
    CHECK(t.has("f", "c.r[2] = A32_LDR((p_base + 0x120u));") && t.has("f", "c.r[3] = 0x4Du;"));
    CHECK(t.has("f", "switch (c.r[15] - p_base) {") && t.row(0x108));
}
// What the analysis may say beside the usual, said by hand: a call that comes back elsewhere, a target that it only expects, a bl that is a far jump, half a bl.
TEST_CASE(sites) {
    using namespace nue::legacy::arm::tool::a32;
    A32Asm a(0x1000);
    a.adr(14, "back");                              // 0x1000
    a.ldr(15, 1);                                   // 0x1004
    a.mov(0, imm(0));
    a.label("back");                                // 0x100C
    a.bx(5);
    a.label("far");                                 // 0x1010, Thumb
    a.t_bl("there");
    a.half(0xF800);                                 // 0x1014: the second half of a bl, alone
    a.label("there");                               // 0x1016
    a.t_bx(14);
    a.t_bl("there");                                // 0x1018: whom it calls reads the table behind it and comes back at one of its places
    a.word(0x00000604);
    a.t_mov(0, 1);                                  // 0x1020
    a.t_bx(14);
    Unit unit;
    unit.program.name = "p";
    unit.program.isa = Isa::V4T;
    Segment s;
    s.address = 0x1000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    unit.program.segments.push_back(std::move(s));
    const Image image(unit.program);
    Analysis analysis;
    const auto function = [&](uint32_t key, const char* name, std::vector<uint32_t> code) -> CodeFunction& {
        CodeFunction& f = analysis.functions[key];
        f.key = key;
        f.name = name;
        for (const uint32_t pc : code) f.code[pc] = image.instruction(pc | (key & 1));
        return f;
    };
    const auto has = [&](uint32_t key, const char* what) { return unit.code[key].find(what) != std::string::npos; };
    CodeFunction& f = function(0x1000, "f", {0x1000, 0x1004, 0x1008, 0x100C});
    f.sites[0x1004] = Site{Way::Call, kUnknown, 0x100C, {}};
    f.sites[0x100C] = Site{Way::Jump, 0x1011, 0, {}};
    CodeFunction& g = function(0x1011, "g", {0x1010, 0x1014, 0x1016});
    g.sites[0x1010] = Site{Way::Jump, 0x1017, 0x1015, {}};
    g.sites[0x1016] = Site{Way::Return, kUnknown, 0, {}};
    CodeFunction& h = function(0x1019, "h", {0x1018, 0x1020, 0x1022});
    h.sites[0x1018] = Site{Way::Switch, kUnknown, 0, {0x1021, 0x1023}};
    h.sites[0x1022] = Site{Way::Return, kUnknown, 0, {}};
    CodeFunction& nothing = function(0x1100, "nothing", {});
    for (const CodeFunction* const each : {&f, &g, &h, &nothing}) emit(unit, image, analysis, *each);
    CHECK(has(0x1100, "A32_UNDEFINED(0x1100u, 0u);"));                                                   // it must not come back with where it is
    CHECK(has(0x1000, "A32_CALL_KEY((A32_LDR(c.r[1])) & ~3u, 0x100Cu);\n        goto L_0000100C;\n"));
    CHECK(has(0x1000, "const uint32_t to = a32_key(c.r[5]);\n        if (to == 0x1011u) {\n        A32_TAIL_KEY(g, 0x1011u);\n        }\n        A32_JUMP(to);\n"));
    CHECK(has(0x1011, "c.r[14] = 0x1015u;\n        goto L_00001016;\n"));
    CHECK(has(0x1011, "A32_CALL_KEY((c.r[14] + 0x0u) | 1u, 0x1017u);"));
    CHECK(has(0x1019, "A32_CALL_KEY_OPEN(0x1017u, 0x101Du);\n        switch (A32_CAME_BACK_TO) {\n        case 0x1021u: A32_CALL_DONE;\n        goto L_00001020;\n"));
    CHECK(has(0x1019, "        goto L_00001022;\n        }\n        A32_CALL_CLOSE(0x101Du);\n        A32_JUMP(0x101Du);\n"));
    CHECK(has(0x1019, "case 0x1023u: goto L_00001022;"));                                               // at the head: a landing, whatever the option says
    CHECK(unit.problems.empty());
}
// Every goto has its label, every label is there once, and what is opened is closed. Over all cases, and with every way to let time pass.
TEST_CASE(whole) {
    for (const uint32_t cpu : {kV4, kV5, kV6}) {
        for (const SafePoints points : {SafePoints::None, SafePoints::Loops, SafePoints::Blocks}) {
            Tool t;
            A32Asm a(0x1000);
            for (const Case& k : cases(cpu)) t.add(a, (k.thumb ? "t:" : "") + k.name, [&] { k.code(a); if (k.thumb) a.t_bx(14); else a.bx(14); a.pool(); });
            t.unit.options.safe_points = points;
            t.unit.options.landings = Landings::All;
            t.unit.options.cycles = {{"io_ends_block", 2}};
            t.run(a, 0x1000, cpu == kV4 ? Isa::V4T : cpu == kV5 ? Isa::V5TE : Isa::V6K);
            CHECK_EQ(t.unit.problems.size(), 0u);
            for (const auto& [key, text] : t.unit.code) {
                CHECK_EQ(count(text, "{"), count(text, "}"));
                CHECK_EQ(count(text, "("), count(text, ")"));
                CHECK_EQ(text.rfind("A32_FUNC(", 0), 0u);
                std::set<std::string> labels;
                for (size_t at = 0; at < text.size(); at = text.find('\n', at) + 1) {
                    const std::string line = text.substr(at, text.find('\n', at) - at);
                    if (line.size() > 3 && line.substr(line.size() - 3) == ": ;") CHECK(labels.insert(line.substr(0, line.size() - 3)).second);
                }
                for (size_t at = text.find("goto "); at != std::string::npos; at = text.find("goto ", at + 1)) CHECK(labels.count(text.substr(at + 5, text.find(';', at) - at - 5)) == 1);
            }
        }
    }
}

TEST_MAIN_BEGIN
RUN(flags);
RUN(flags_after_a_return);
RUN(literals);
RUN(time_passes);
RUN(landings);
RUN(loaded_anywhere);
RUN(sites);
RUN(whole);
TEST_MAIN_END
