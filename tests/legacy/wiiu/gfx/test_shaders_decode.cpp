// The microcode taken apart: every field of every kind of word, written by latte_asm.hpp and read back, as text and as numbers; and damaged programs.
#include "latte_asm.hpp"
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "nue_test.h"
#include "shaders/microcode/program.hpp"

#include <cstdio>
#include <string>

namespace latte = nue::legacy::wiiu::latte;
namespace microcode = nue::legacy::wiiu::latte::microcode;
using namespace latte_asm;

static void same_text(const std::vector<uint32_t>& words, const std::string& expected) {
    const std::string text = latte::disassemble(words);
    CHECK(text == expected);
    if (text != expected) std::printf("---- got\n%s---- expected\n%s", text.c_str(), expected.c_str());
}

TEST_CASE(arithmetic_as_text) {
    Program p;
    p.alu({{op(op2::MUL, x(1), r(2, 1), c(3, 2)).clamp(), op(op2::ADD, y(1), -r(2, 0), absolute(r(4, 3))).times2(), mov(w(1), lit(0.25f)), op(op2::RECIP_IEEE, z(1), pv(0))},
           {op3i(op3::MULADD, x(5), kc0(4, 1), -kc1(2, 0), ps()), op(op2::PRED_SETGT, none(1), r(0, 0), zero()).execute().predicates()},
           {mov(relative(x(6)), relative(r(7, 0))).indexed(1).when(true)}},
          PUSH_BEFORE, {3, 2, 1}, {4, 1, 2});
    same_text(p.words(),
              "00 ALU_PUSH_BEFORE: ADDR(2) CNT(8) KCACHE0(CB3:32-47) KCACHE1(CB4:16-47)\n"
              "      0  x: MUL R1.x, R2.y, C3.z CLAMP\n"
              "         y: ADD*2 R1.y, -R2.x, |R4.w|\n"
              "         w: MOV R1.w, (0x3E800000, 0.25)\n"
              "         t: RECIP_IEEE R1.z, PV.x\n"
              "      1  x: MULADD R5.x, KC0_4.y, -KC1_2.x, PS\n"
              "         y: PRED_SETGT ____, R0.x, 0 UPDATE_EXEC UPDATE_PRED\n"
              "      2  x: MOV R[6 + AR.y].x, R[7 + AR.y].x PRED(1)\n"
              "01 NOP\n"
              "END_OF_PROGRAM\n");
}

TEST_CASE(units_of_a_group) {
    // The unit follows from the channel that is written; the scalar unit takes what is left, and what only it can do.
    Program p;
    p.alu({{mov(x(1), r(0, 0)), mov(x(2), r(0, 1))}, {op(op2::SIN, x(1), r(0, 0))}, {mov(w(1), r(0, 0)), op(op2::MULLO_INT, y(1), r(0, 0), r(0, 1))}});
    microcode::Program out;
    std::string error;
    CHECK(microcode::decode(p.words(), out, &error));
    CHECK_STR(error.c_str(), "");
    const auto& g = out.cf[0].alu.groups;
    CHECK_EQ(g.size(), size_t(3));
    CHECK_EQ(int(g[0].instructions[0].unit), 0);
    CHECK_EQ(int(g[0].instructions[1].unit), 4);
    CHECK_EQ(int(g[1].instructions[0].unit), 4);
    CHECK_EQ(int(g[2].instructions[0].unit), 3);
    CHECK_EQ(int(g[2].instructions[1].unit), 4);
}

TEST_CASE(literals) {
    // Three of them take four words; an equal one shares its place.
    Program p;
    p.alu({{op(op2::ADD, x(1), lit(1.5f), lit(2.5f)), op(op2::ADD, y(1), lit(1.5f), lit(-3))}, {mov(z(1), lit(7u))}});
    microcode::Program out;
    CHECK(microcode::decode(p.words(), out, nullptr));
    const auto& g = out.cf[0].alu.groups;
    CHECK_EQ(g.size(), size_t(2));
    CHECK_EQ(int(g[0].literal_count), 4);
    CHECK_EQ(g[0].instructions[1].source[0].literal, 0x3FC00000u);
    CHECK_EQ(g[0].instructions[1].source[1].literal, 0xFFFFFFFDu);
    CHECK_EQ(int(g[1].literal_count), 2);
    CHECK_EQ(g[1].instructions[0].source[0].literal, 7u);
}

TEST_CASE(fetches_as_text) {
    Program p;
    Tex a;
    a.op = 16; a.resource = 3; a.sampler = 2; a.target = 5; a.source = 6; a.select = {2, 1, 0, 5}; a.from = {0, 1, 4, 7}; a.bias = -24; a.normalized = 14; a.offset = {1, -4, 0};
    Tex b;
    b.op = 27; b.resource = 15; b.sampler = 15; b.target = 127; b.source = 127;
    Vtx v;
    v.op = 1; v.type = 1; v.buffer = 163; v.source_channel = 3; v.target = 9; v.format = 26; v.number = 0; v.is_signed = true; v.endian = 2; v.offset = 0x123; v.bytes = 4;
    v.select = {0, 1, 2, 5};
    p.tex({a, b}).vtx({v});
    same_text(p.words(),
              "00 TEX: ADDR(2) CNT(2)\n"
              "      0  SAMPLE R5.zyx1, R6.xy0_, t3, s2 LOD_BIAS(-1.5) OFFSET(0.5, -2, 0) UNNORM(x)\n"
              "      1  SAMPLE_C_LZ R127.xyzw, R127.xyzw, t15, s15\n"
              "01 VTX: ADDR(6) CNT(1)\n"
              "      2  SEMANTIC S9.xyz1, R0.w, buffer 163 + 291, FMT(26) SIGNED NORM ENDIAN(8IN32) INSTANCE_DATA MEGA(4)\n"
              "END_OF_PROGRAM\n");
}

TEST_CASE(scratch_as_text) {
    Program p;
    p.memory(SCRATCH, 4, 10, 15, 3, 127, 4, 0).memory(SCRATCH, 0, 1, 3, 1, 9, 4, 15);
    Mem a, b;
    a.base = 4; a.target = 20; a.burst = 3;
    b.target = 1; b.index = 9; b.index_channel = 2; b.array_size = 16; b.format = 34; b.number = 1; b.select = {3, 7, 4, 5};
    p.mem({a, b}).mem({a}, TEX);
    same_text(p.words(),
              "00 MEM_SCRATCH WRITE(4), R10-12.xyzw ELEM_SIZE(4) ARRAY_SIZE(1)\n"
              "01 MEM_SCRATCH WRITE_IND(0 + R9.x * 4), R1.xy__ ELEM_SIZE(4) ARRAY_SIZE(16)\n"
              "02 VTX: ADDR(4) CNT(2)\n"
              "      0  READ_SCRATCH R20-22.xyzw, (4), FMT(35) UNSIGNED NORM ENDIAN(NONE) ELEM_SIZE(4) ARRAY_SIZE(1)\n"
              "      1  READ_SCRATCH R1.w_01, (0 + R9.z * 4), FMT(34) UNSIGNED INT ENDIAN(NONE) ELEM_SIZE(4) ARRAY_SIZE(16)\n"
              "03 TEX: ADDR(8) CNT(1)\n"
              "      2  READ_SCRATCH R20-22.xyzw, (4), FMT(35) UNSIGNED NORM ENDIAN(NONE) ELEM_SIZE(4) ARRAY_SIZE(1)\n"
              "END_OF_PROGRAM\n");
}

TEST_CASE(sixteen_fetches_in_a_clause) {
    Program p;
    p.tex(std::vector<Tex>(16)).tex(std::vector<Tex>(9));
    microcode::Program out;
    CHECK(microcode::decode(p.words(), out, nullptr));
    CHECK_EQ(out.cf[0].fetch.size(), size_t(16));
    CHECK_EQ(out.cf[1].fetch.size(), size_t(9));
}

TEST_CASE(flow_and_exports_as_text) {
    Program p;
    p.flow(LOOP_START, 6, 0, ACTIVE, 5).flow(PUSH, 3, 0, WHEN, 9).flow(LOOP_BREAK, 5).flow(POP, 4, 1).flow(JUMP, 6, 2, UNLESS, 31).flow(LOOP_END, 1);
    p.exports(EXPORT, 2, 4, 10, 3).exports(EXPORT_DONE, 1, 61, 2, 1, {3, 4, 5, 7}).export_pixel(0, 1);
    p.memory(RING, 8, 3, 7, 2, 12).memory(STREAM1, 5, 1, 1, 1, 127, 1);
    same_text(p.words(),
              "00 LOOP_START i5 ADDR(6)\n"
              "01 PUSH ADDR(3) COND(b9)\n"
              "02 LOOP_BREAK ADDR(5)\n"
              "03 POP POP_CNT(1)\n"
              "04 JUMP POP_CNT(2) ADDR(6) COND(!b31)\n"
              "05 LOOP_END ADDR(1)\n"
              "06 EXPORT PARAM4-6, R10-12.xyzw\n"
              "07 EXPORT_DONE POS1, R2.w01_\n"
              "08 EXPORT_DONE PIX0, R1.xyzw\n"
              "09 MEM_RING WRITE_IND(8 + R12.x * 4), R3-4.xyz_ ELEM_SIZE(4) ARRAY_SIZE(4096)\n"
              "10 MEM_STREAM1 WRITE(5), R1.x___ ELEM_SIZE(1) ARRAY_SIZE(4096)\n"
              "END_OF_PROGRAM\n");
}

TEST_CASE(subroutines) {
    Program p;
    p.flow(CALL, 0).export_pixel(0, 0).end();
    p.target(0, p.here());
    p.alu({{mov(x(0), one())}}).flow(RETURN);
    microcode::Program out;
    std::string error;
    CHECK(microcode::decode(p.words(), out, &error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(out.cf.size(), size_t(4));
    CHECK_EQ(out.subroutines.size(), size_t(1));
    CHECK(out.at(2) && out.at(2)->kind == microcode::CfKind::Alu);
    CHECK(out.at(4) == nullptr);
}

TEST_CASE(every_instruction_has_its_name) {
    CHECK_STR(microcode::alu_info(false, 0x00)->name, "ADD");
    CHECK_STR(microcode::alu_info(false, 0x7E)->name, "PRED_SETGE_64");
    CHECK_STR(microcode::alu_info(true, 0x1E)->name, "CNDGE_INT");
    CHECK(microcode::alu_info(false, 0x54) == nullptr);
    CHECK(microcode::alu_info(true, 0x1B) == nullptr);
    CHECK(microcode::alu_info(false, 0x400) == nullptr);
    for (uint32_t n = 0; n < 32; ++n) CHECK(microcode::texture_name(n) != nullptr);
}

TEST_CASE(damaged_programs) {
    const auto fails = [](std::vector<uint32_t> words, const char* reason) {
        microcode::Program out;
        std::string error;
        CHECK(!microcode::decode(words, out, &error));
        const bool said = error.find(reason) != std::string::npos;
        CHECK(said);
        if (!said) std::printf("  \"%s\" is not in \"%s\"\n", reason, error.c_str());
    };
    fails({}, "empty");
    fails({0}, "empty");
    fails({0, 1u << 31}, "past the end");                                              // no END_OF_PROGRAM
    Program p;
    p.alu({{mov(x(1), lit(1.0f))}}).export_pixel(0, 1);
    std::vector<uint32_t> words = p.words();
    std::vector<uint32_t> cut(words.begin(), words.end() - 1);
    fails(cut, "CF 0");                                                                // half of a literal is gone
    words[0] = 0x3FFFFF;
    fails(words, "CF 0");                                                              // the clause is somewhere else
    Program unknown;
    unknown.alu({{op(0x55, x(1), zero())}});
    fails(unknown.words(), "0x55");
    Program flow;
    flow.flow(0x1F);
    fails(flow.words(), "CF 0");
    Program away;
    away.flow(CALL, 500).export_pixel(0, 0);
    fails(away.words(), "outside of the program");
    // The text says as much as could be read, and why it stops.
    CHECK(latte::disassemble(std::vector<uint32_t>{0, 1u << 31}).find("; ") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(arithmetic_as_text);
    RUN(units_of_a_group);
    RUN(literals);
    RUN(fetches_as_text);
    RUN(scratch_as_text);
    RUN(sixteen_fetches_in_a_clause);
    RUN(flow_and_exports_as_text);
    RUN(subroutines);
    RUN(every_instruction_has_its_name);
    RUN(damaged_programs);
TEST_MAIN_END
