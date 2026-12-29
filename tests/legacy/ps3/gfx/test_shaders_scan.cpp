// Finding programs in memory, their constants, their keys, and their text.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {
FragmentProgram two_constants(float first, float second) {
    FragmentProgram f;
    f.op(fp::MUL, R(0), f_in(fp::COL0), k(first, 2, 3, 4));
    f.op(fp::ADD, R(0), R(0), k(second));
    f.end();
    return f;
}
}  // namespace

TEST_CASE(fragment_constants_are_found_and_masked) {
    std::vector<uint8_t> memory = two_constants(1, 5).bytes();
    const size_t size = memory.size();
    memory.resize(size + 64, 0xEE);                                            // what lies behind the program is not its business
    FragmentSource source;
    std::vector<uint32_t> masked;
    CHECK(scan_fragment_program(memory, source, masked));
    CHECK_EQ(source.bytes, uint32_t(size));
    CHECK_EQ(source.bytes, 64u);
    CHECK_EQ(source.constant_offsets.size(), size_t(2));
    CHECK(source.constant_offsets == std::vector<uint32_t>({16, 48}));
    CHECK_EQ(masked.size(), size_t(16));
    const auto words = two_constants(1, 5).words();
    for (uint32_t i = 0; i < 4; ++i) CHECK(masked[i] == words[0][i] && masked[4 + i] == 0 && masked[8 + i] == words[2][i] && masked[12 + i] == 0);

    std::array<std::byte, 32> bytes{};
    read_fragment_constants(memory, source, bytes);
    float values[8];
    std::memcpy(values, bytes.data(), 32);
    CHECK(values[0] == 1 && values[1] == 2 && values[2] == 3 && values[3] == 4 && values[4] == 5 && values[7] == 5);
}

TEST_CASE(programs_that_differ_in_constants_share_a_key) {
    FragmentKey a, b, other;
    FragmentSource source;
    CHECK(scan_fragment_program(two_constants(1, 5).bytes(), source, a.program));
    CHECK(scan_fragment_program(two_constants(-3, 0.125f).bytes(), source, b.program));
    CHECK(a == b);
    FragmentProgram f = two_constants(1, 5);
    f.sat();
    CHECK(scan_fragment_program(f.bytes(), source, other.program));
    CHECK(a != other);
}

// A constant patched in memory shows in the next picture without a new shader.
TEST_CASE(patched_constants) {
    FragmentRun r;
    r.input(kVaryingFrontColor, {1, 0.5f, 0.25f, 1});
    CHECK(r.run(two_constants(1, 5)));
    CHECK_VEC(r.color(), {6, 6, 5.75f, 9});
    const std::vector<uint32_t> code = r.shader.spirv;
    const uint32_t ten = bits(10.0f);
    const uint8_t patch[4] = {uint8_t(ten >> 8), uint8_t(ten), uint8_t(ten >> 24), uint8_t(ten >> 16)};
    std::memcpy(r.memory.data() + 16, patch, 4);
    FragmentKey again = r.key;
    FragmentSource source;
    CHECK(scan_fragment_program(r.memory, source, again.program));
    CHECK(again == r.key);
    CHECK(r.run());
    CHECK_VEC(r.color(), {15, 6, 5.75f, 9});
    CHECK(translate_fragment(again, source).shader.spirv == code);
}

TEST_CASE(fragment_ends) {
    FragmentSource source;
    std::vector<uint32_t> masked;
    FragmentProgram open;
    open.op(fp::MOV, R(0), f_in(fp::COL0));
    CHECK(!scan_fragment_program(open.bytes(), source, masked));
    CHECK(!scan_fragment_program({}, source, masked));
    std::vector<uint8_t> cut = two_constants(1, 2).bytes();
    cut.resize(cut.size() - 16);                                               // the last constant is missing
    CHECK(!scan_fragment_program(cut, source, masked));

    // The end bit in the middle, where a branch goes round it, and a subroutine behind it.
    FragmentProgram f;
    f.cal("sub");
    f.op(fp::MOV, R(0), R(1)).end();
    f.label("sub");
    f.op(fp::MOV, R(1), k(3));
    f.ret();
    f.op(fp::MOV, R(0), k(9)).end();                                           // of another program
    CHECK(scan_fragment_program(f.bytes(), source, masked));
    CHECK_EQ(source.bytes, 5u * 16);
    CHECK_EQ(source.constant_offsets.size(), size_t(1));
}

TEST_CASE(vertex_programs_are_followed) {
    VertexProgram p;
    p.vec(vp::MOV, O(vp::HPOS), v(0));
    p.jump(vp::CLI, "sub");
    p.vec(vp::MOV, O(vp::COL0), R(1)).end();
    p.vec(vp::MOV, O(vp::COL1), R(1));                                         // no way leads here
    p.label("sub");
    p.vec(vp::MOV, R(1), v(3));
    p.jump(vp::RET);

    std::vector<std::array<uint32_t, 4>> memory(512);
    const auto words = p.words(100);
    std::copy(words.begin(), words.end(), memory.begin() + 100);
    memory[106] = {1, 2, 3, 4};                                                // of another program
    VertexKey key;
    CHECK(scan_vertex_program(memory, 100, key));
    CHECK(key.start == 100 && key.first == 100);
    CHECK_EQ(key.program.size(), size_t(6));
    CHECK(key.program[0] == words[0] && key.program[5] == words[5]);
    CHECK((key.program[3] == std::array<uint32_t, 4>{}));

    // A program may begin behind its subroutine.
    VertexProgram q;
    q.label("sub");
    q.vec(vp::MOV, R(1), v(3));
    q.jump(vp::RET);
    q.jump(vp::CLI, "sub");
    q.vec(vp::MOV, O(vp::COL0), R(1)).end();
    CHECK(scan_vertex_program(q.words(), 2, key));
    CHECK(key.start == 2 && key.first == 0 && key.program.size() == 4);

    VertexProgram open;
    open.vec(vp::MOV, O(vp::HPOS), v(0));
    CHECK(!scan_vertex_program(open.words(), 0, key));
    CHECK(key.program.empty());
    CHECK(!scan_vertex_program(memory, 600, key));
}

TEST_CASE(vertex_text) {
    VertexProgram p;
    p.vec(vp::MUL, R(1, "xyz"), v(0), c(12).x()).with(vp::RSQ, O(vp::TEX0, "w"), abs(R(2).x()));
    p.vec(vp::MAD, R(1, "xyz"), v(0), c(12).x(), -R(2));
    p.vec(vp::DP4, O(vp::HPOS, "x"), v(0), c(4).by(1, 'y')).sat().when(GT, "z", 0);
    p.jump(vp::BRI, "end").when(NE, "x", 1);
    p.vec(vp::ARL, A(0, "x"), v(1).x());
    p.vec(vp::SLT, RC("x"), R(0), R(3)).cc(1);
    p.label("end");
    p.sca(vp::RCP, R(5, "y"), R(5).w()).end();
    CHECK_STR(disassemble_vertex(p.words()).c_str(),
        "0: MUL R1.xyz, v[0], c[12].x | RSQ o[TEX0].w, |R2.x|\n"
        "1: MAD R1.xyz, v[0], c[12].x, -R2\n"
        "2: DP4_SAT o[HPOS].x (GT0.z), v[0], c[A1.y + 4]\n"
        "3: BRI 6 (NE1.x)\n"
        "4: ARL A0.x, v[1].x\n"
        "5: SLTC1 RC.x, R0, R3\n"
        "6: RCP R5.y, R5.w END\n");
}

TEST_CASE(fragment_text) {
    FragmentProgram f;
    f.op(fp::TEX, H(0), f_in(fp::TEX0 + 1)).unit(3).precision(fp::Half);
    f.op(fp::MAD, R(1, "xyz"), -H(0), k(1, 0.5f, 0, -2).y(), abs(R(2).sw("wzyx"))).sat().scale(fp::Times2).when(LT, "x", 1).cc();
    f.ife("else", "end").when(EQ, "y");
    f.label("else");
    f.label("end");
    f.loop(3, 2, -1, "after");
    f.op(fp::MOV, R(0), f_tex_at(-4));
    f.label("after");
    f.op(fp::MOV, H(63, "w"), R(0).x()).end();
    CHECK_STR(disassemble_fragment(f.bytes()).c_str(),
        "0: TEXH H0, f[TEX1], texture[3]\n"
        "1: MADRC_m2_SAT R1.xyz (LT1.x), -H0, {1, 0.5, 0, -2}.y, |R2.wzyx|\n"
        "3: IFE (EQ0.y) else 4 end 4\n"
        "4: LOOP 3 times from 2 by -1 end 6\n"
        "5: MOVR R0, f[TEX(aL + -4)]\n"
        "6: MOVR H63.w, R0.x END\n");
}

TEST_MAIN_BEGIN
RUN(fragment_constants_are_found_and_masked);
RUN(programs_that_differ_in_constants_share_a_key);
RUN(patched_constants);
RUN(fragment_ends);
RUN(vertex_programs_are_followed);
RUN(vertex_text);
RUN(fragment_text);
TEST_MAIN_END
