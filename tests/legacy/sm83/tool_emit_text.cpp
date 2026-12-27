// The text of instructions and functions, on analyses written by hand. That the text does what the processor does is shown by running it (test_single, test_guests, test_random); here is what does not show there: that
// every instruction takes the time that the table of the instruction set gives it, where functions are cut, and which way control takes between them.
#include "emit/function.hpp"
#include "emit_bench.hpp"
#include "nue_test.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

// Machine cycles of the statements: tick(c, n), one for each access, two for a PUSH or a POP.
static unsigned cycles(const std::string& text) {
    unsigned n = 0;
    for (size_t at = text.find("tick(c, "); at != std::string::npos; at = text.find("tick(c, ", at + 1)) n += unsigned(text[at + 8] - '0');
    return n + count(text, " read(c, ") + count(text, " write(c, ") + 2 * (count(text, "ops::push(c, ") + count(text, "ops::pop(c)"));
}
static isa::Instruction instruction(uint16_t address, unsigned op, uint16_t operand = 0) {
    const uint8_t plain[3] = {uint8_t(op), uint8_t(operand), uint8_t(operand >> 8)}, prefixed[3] = {0xCB, uint8_t(op), 0};
    return isa::decode(address, op & 0x100 ? prefixed : plain);
}

static bool is(const std::string& text, const std::string& expected) {
    if (text != expected) std::printf("  \"%s\", not \"%s\"\n", text.c_str(), expected.c_str());
    return text == expected;
}

TEST_CASE(time_of_every_instruction) {
    unsigned written = 0;
    for (unsigned op = 0; op < 0x200; ++op) {
        if (op == 0xCB) continue;                                  // the first byte of the others
        const isa::Row row = isa::row(op);
        const Location where = at(0, 0x1000);
        const isa::Instruction i = instruction(0x1000, op, 0x1234);
        const std::string text = emit_instruction(where, i, {});
        if (!(row.flags & isa::kExists)) {                         // data, or an instruction that stops the console: the interpreter's
            CHECK(!translated(where, i));
            CHECK(is(text, "{ SM83_LEAVE(0x1000) }"));
            continue;
        }
        ++written;
        const size_t condition = text.find("if (");
        CHECK_EQ(condition != std::string::npos, (row.flags & isa::kConditional) != 0);
        const bool good = cycles(text.substr(0, condition)) == row.cycles && cycles(text) == row.cycles_taken;
        if (!good) std::printf("  %s: %s\n", isa::text(op).c_str(), text.c_str());
        CHECK(good);
    }
    CHECK_EQ(written, 500u);
}

TEST_CASE(words_of_the_contract) {
    const Location where = at(0, 0x0150);
    const Inside inside = {at(0, 0x0140), at(0, 0x0150), at(3, 0x4000)};
    const auto text = [&](unsigned op, uint16_t operand) { return emit_instruction(where, instruction(0x0150, op, operand), inside); };
    CHECK(is(text(0xFE, 0x1D), "{ tick(c, 2); ops::cp(c, 0x1D); }"));
    CHECK(is(text(0x20, 0xEE), "{ tick(c, 2); if (ops::when<0>(c)) { tick(c, 1); goto L_0140; } }"));
    CHECK(is(text(0x20, 0x09), "{ tick(c, 2); if (ops::when<0>(c)) { tick(c, 1); SM83_LEAVE(0x015B) } }"));
    CHECK(is(text(0xCD, 0x4A20), "{ tick(c, 4); ops::push(c, 0x0153); SM83_LEAVE(0x4A20) }"));
    CHECK(is(text(0xCD, 0x0140), "{ tick(c, 4); ops::push(c, 0x0153); SM83_LEAVE(0x0140) }"));       // a call leaves, also to its own function
    CHECK(is(text(0xC3, 0x4000), "{ tick(c, 4); SM83_LEAVE(0x4000) }"));                             // bank 3 is not where this one is
    CHECK(is(text(0xC9, 0), "{ tick(c, 1); const uint16_t to = ops::pop(c); tick(c, 1); SM83_LEAVE(to) }"));
    CHECK(is(text(0x08, 0xFFFF), "{ tick(c, 3); write(c, 0xFFFF, uint8_t(c.sp)); write(c, 0x0000, uint8_t(c.sp >> 8)); }"));
    CHECK(is(text(0x76, 0), "{ tick(c, 1); c.halted = 1; attention(c); SM83_LEAVE(0x0151) }"));
    CHECK(is(text(0x1C6, 0), "{ tick(c, 2); const uint8_t v = read(c, hl(c)); write(c, hl(c), uint8_t(v | 0x01)); }"));

    // An instruction whose bytes go on in the other window is not translated; one that ends with the window is, and leaves.
    CHECK(translated(at(0, 0x3FFD), instruction(0x3FFD, 0x01)) && !translated(at(0, 0x3FFE), instruction(0x3FFE, 0x01)) && !translated(at(5, 0x7FFF), instruction(0x7FFF, 0x106)));
    CHECK(is(emit_instruction(at(0, 0x3FFE), instruction(0x3FFE, 0x01, 0x5634), {}), "{ SM83_LEAVE(0x3FFE) }"));
}

TEST_CASE(a_function) {
    Bench b("@0:0100\nJP main\n@0:0150\nmain:\nLD B,04\nloop:\nDEC B\nJR NZ,loop\nCALL 0160\nend:\nJR end\n@0:0160\nRET\n");
    b.code(at(0, 0x0150), "main \\ loop");
    b.code(at(0, 0x0160));
    const std::vector<Run> runs = split(b.analysis, "x_", {});
    CHECK_EQ(runs.size(), size_t(1));                              // six bytes of nothing do not cut
    if (runs.size() != 1) return;
    CHECK(is(runs[0].name, "x_sm83_b000_0150"));
    CHECK_EQ(runs[0].code.size(), size_t(6));
    CHECK_EQ(runs[0].end, 0x0161u);
    const std::string text = emit_function(runs[0], b.analysis, {});
    CHECK(holds(text, "void x_sm83_b000_0150(Context& c) {\n    switch (c.pc) {\n        case 0x0150: goto E_0150; case 0x0152: goto E_0152; "));
    CHECK(holds(text, "\n        default: step(c); return;\n    }\n"));
    CHECK(holds(text, "    // ---- main ? loop\nL_0150: SM83_BOUNDARY(0x0150)\nE_0150: { tick(c, 2); c.b = 0x04; }"));
    CHECK(holds(text, "goto L_0152; } }"));
    CHECK(holds(text, "// JR NZ,0152\n"));
    CHECK_EQ(count(text, "SM83_BOUNDARY"), 6u);
    CHECK_EQ(count(text, "SM83_LEAVE"), 2u);                       // the CALL and the RET: everything else goes on inside
}

TEST_CASE(overlapping_instructions) {
    // 0150 is LD A,04 and 0151 is INC B; both go on at 0152.
    Bench b("@0:0150\nDB 3E,04\nLD C,A\nRET\n");
    b.code(at(0, 0x0150));
    b.code(at(0, 0x0151));
    const std::vector<Run> runs = split(b.analysis, "", {});
    CHECK_EQ(runs.size(), size_t(1));
    if (runs.size() != 1) return;
    CHECK_EQ(runs[0].code.size(), size_t(4));
    const std::string text = emit_function(runs[0], b.analysis, {});
    CHECK(holds(text, "E_0150: { tick(c, 2); c.a = 0x04; } goto L_0152;"));
    CHECK(holds(text, "E_0151: { tick(c, 1); c.b = ops::inc(c, c.b); }  "));
    CHECK_EQ(count(text, " goto L_"), 1u);
}

TEST_CASE(where_functions_are_cut) {
    // 32 bytes without code do not cut, 33 do.
    for (const unsigned gap : {32u, 33u}) {
        Bench b("@0:0200\nRET\n");
        const uint16_t second = uint16_t(0x0201 + gap);
        b.config.rom[second] = 0xC9;
        b.code(at(0, 0x0200));
        b.code(at(0, second));
        CHECK_EQ(split(b.analysis, "", {}).size(), size_t(gap == 32 ? 1 : 2));
    }
    // A long run is cut by the number of its instructions, and the first part goes to the second through the loop.
    Bench b("@1:7F00\nend:\nJR end\n");
    for (unsigned i = 0; i < 0x3F00; ++i) b.config.rom[0x4000 + i] = 0x3C;                                                    // INC A
    b.code(at(1, 0x4000));
    std::vector<Run> runs = split(b.analysis, "", {});
    CHECK_EQ(runs.size(), size_t(11));                             // 16,129 instructions
    for (size_t n = 0; n + 1 < runs.size(); ++n) CHECK_EQ(runs[n].code.size(), size_t(1500));
    if (runs.size() > 1) {
        CHECK(is(runs[1].name, "sm83_b001_45DC"));
        CHECK(holds(emit_function(runs[0], b.analysis, {}), "E_45DB: { tick(c, 1); c.a = ops::inc(c, c.a); } SM83_LEAVE(0x45DC)"));
        CHECK(holds(emit_function(runs.back(), b.analysis, {}), "{ tick(c, 3); goto L_7F00; }"));
    }
    CHECK_EQ(split(b.analysis, "", {}, {32, 100000}).size(), size_t(1));

    // The end of a window: the last instruction leaves, and one that goes past it is in no function.
    Bench edge("@0:3FFC\nNOP\nLD A,01\nNOP\n@1:4000\nRET\n@1:7FFE\nNOP\nDB C3\n");
    edge.code(at(0, 0x3FFC));
    edge.code(at(1, 0x4000));
    edge.code(at(1, 0x7FFE));
    runs = split(edge.analysis, "", {});
    CHECK_EQ(runs.size(), size_t(3));
    if (runs.size() != 3) return;
    CHECK(holds(emit_function(runs[0], edge.analysis, {}), "E_3FFF: { tick(c, 1); } SM83_LEAVE(0x4000)"));
    CHECK_EQ(runs[2].code.size(), size_t(1));
    CHECK(holds(emit_function(runs[2], edge.analysis, {}), "E_7FFE: { tick(c, 1); } SM83_LEAVE(0x7FFF)"));
}

TEST_CASE(a_place_with_a_hook) {
    Bench b("@0:0150\nLD B,04\nloop:\nDEC B\nJR NZ,loop\nRET\n");
    b.code(at(0, 0x0150));
    const std::set<Location> hooked = {at(0, 0x0152)};
    const std::vector<Run> runs = split(b.analysis, "", hooked);
    CHECK_EQ(runs.size(), size_t(2));
    if (runs.size() != 2) return;
    CHECK(holds(emit_function(runs[0], b.analysis, hooked), "c.b = 0x04; } SM83_LEAVE(0x0152)"));        // not into the function, but to the loop, which finds the hook
    const std::string text = emit_function(runs[1], b.analysis, hooked);
    CHECK(holds(text, "case 0x0152: goto E_0152;"));               // the hook can still call it
    CHECK(holds(text, "{ tick(c, 1); SM83_LEAVE(0x0152) } }"));
    CHECK_EQ(count(text, "goto L_"), 0u);
}

TEST_CASE(names_of_views) {
    Bench b("@1:4150\nRET\n@0:0150\nRET\n");
    b.code(at(0, 0x0150));
    b.code(at(1, 0x0150));
    b.code(at(1, 0x4150));
    b.code(at(0, 0x4150));
    const std::vector<Run> runs = split(b.analysis, "", {});
    CHECK_EQ(runs.size(), size_t(4));
    if (runs.size() != 4) return;
    CHECK(is(runs[0].name, "sm83_b000_0150"));
    CHECK(is(runs[1].name, "sm83_w001_0150"));
    CHECK(is(runs[2].name, "sm83_b000_4150"));
    CHECK(is(runs[3].name, "sm83_b001_4150"));
}

TEST_MAIN_BEGIN
RUN(time_of_every_instruction);
RUN(words_of_the_contract);
RUN(a_function);
RUN(overlapping_instructions);
RUN(where_functions_are_cut);
RUN(a_place_with_a_hook);
RUN(names_of_views);
TEST_MAIN_END
