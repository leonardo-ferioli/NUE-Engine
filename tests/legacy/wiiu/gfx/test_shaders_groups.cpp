// What surrounds an operation: the order inside of a group, PV and PS, modifiers, predicates that choose instructions, registers and constants with an index, windows of uniform blocks.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;

TEST_CASE(a_group_reads_before_it_writes) {
    Program p;
    p.alu({{mov(x(0), r(0, 1)), mov(y(0), r(0, 0))}});                                 // an exchange
    p.export_pixel(0, 0);
    Machine m(pixel_key(p));
    m.call.inputs[0] = floats(1, 2, 3, 4);
    m.run();
    CHECK_NEAR(m.number(0, 0), 2, 0);
    CHECK_NEAR(m.number(0, 1), 1, 0);
    CHECK_NEAR(m.number(0, 2), 3, 0);
}

TEST_CASE(results_of_the_group_before) {
    Program p;
    p.alu({{op(op2::ADD, none(0), r(0, 0), one()), op(op2::ADD, none(1), r(0, 1), one()), op(op2::RECIP_IEEE, none(2), r(0, 2))},
           {mov(x(1), pv(0)), mov(y(1), pv(1)), mov(z(1), ps())},
           {mov(w(1), pv(2))}});                                                       // of the second group: PV follows every group
    p.export_pixel(0, 1).export_pixel(1, 0);
    Machine m(pixel_key(p));
    m.call.inputs[0] = floats(1, 2, 4, 9);
    m.run();
    CHECK_NEAR(m.number(0, 0), 2, 0);
    CHECK_NEAR(m.number(0, 1), 3, 0);
    CHECK_NEAR(m.number(0, 2), 0.25, 1e-7);
    CHECK_NEAR(m.number(0, 3), 0.25, 1e-7);
    CHECK_NEAR(m.number(1, 0), 1, 0);                                                  // write mask 0: the register keeps what it had
}

TEST_CASE(the_scalar_unit_writes_last) {
    Program p;
    p.alu({{mov(x(1), one()), mov(x(1), lit(5.0f))}, {mov(y(1), pv(0)), mov(z(1), ps())}});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.run();
    CHECK_NEAR(m.number(0, 0), 5, 0);
    CHECK_NEAR(m.number(0, 1), 1, 0);
    CHECK_NEAR(m.number(0, 2), 5, 0);
}

TEST_CASE(modifiers) {
    Program p;
    p.alu({{op(op2::ADD, x(1), r(0, 0), r(0, 1)).times2(), op(op2::ADD, y(1), r(0, 0), r(0, 1)).times4().clamp(), op(op2::ADD, z(1), -r(0, 0), absolute(r(0, 2))).halved(),
            mov(w(1), -absolute(r(0, 1))).clamp()},
           {mov(x(2), -r(0, 0)), mov(y(2), absolute(r(0, 2))), op3i(op3::MULADD, z(2), r(0, 0), -r(0, 1), -r(0, 2)).clamp(), op3i(op3::CNDGT, w(2), r(0, 0), -r(0, 1), r(0, 2))}});
    p.export_pixel(0, 1).export_pixel(1, 2);
    Machine m(pixel_key(p));
    m.call.inputs[0] = floats(1, 0.25f, -3, 0);
    m.run();
    CHECK_NEAR(m.number(0, 0), 2.5, 0);
    CHECK_NEAR(m.number(0, 1), 1, 0);
    CHECK_NEAR(m.number(0, 2), 1, 0);                                                  // (-1 + 3) / 2
    CHECK_NEAR(m.number(0, 3), 0, 0);
    CHECK_NEAR(m.number(1, 0), -1, 0);
    CHECK_NEAR(m.number(1, 1), 3, 0);
    CHECK_NEAR(m.number(1, 2), 1, 0);                                                  // -0.25 + 3, cut at 1
    CHECK_NEAR(m.number(1, 3), -0.25, 0);
}

TEST_CASE(reductions) {
    Program p;
    const std::array<Src, 4> a{r(0, 0), r(0, 1), r(0, 2), r(0, 3)}, b{r(1, 0), r(1, 1), r(1, 2), r(1, 3)};
    p.alu({reduction(op2::DOT4, 2, 1, a, b), reduction(op2::DOT4_IEEE, 2, 2, a, {r(1, 0), r(1, 1), r(1, 2), zero()}), reduction(op2::MAX4, 2, 4, a, {}), {mov(w(2), pv(1))}});
    p.export_pixel(0, 2);
    Machine m(pixel_key(p, 2));
    m.call.inputs[0] = floats(1, 2, 3, 4);
    m.call.inputs[1] = floats(5, 6, 7, -8);
    m.run();
    CHECK_NEAR(m.number(0, 0), 6, 0);
    CHECK_NEAR(m.number(0, 1), 38, 0);
    CHECK_NEAR(m.number(0, 2), 4, 0);
    CHECK_NEAR(m.number(0, 3), 4, 0);                                                  // the result is in all four of PV

    Program broken;
    broken.alu({{op(op2::DOT4, x(1), r(0, 0), r(0, 0)), op(op2::DOT4, y(1), r(0, 0), r(0, 0))}});
    refused(pixel_key(broken), "DOT4");
}

TEST_CASE(faces_of_a_cube) {
    Program p;
    p.alu({cube(1, 0)});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    // The direction, then t, s, twice the major axis, the face.
    static constexpr float kCases[][7] = {
        {2, 0.5f, -1, -0.5f, 1, 4, 0},  {-2, 0.5f, -1, -0.5f, -1, -4, 1}, {0.5f, 3, 1, 1, 0.5f, 6, 2},
        {0.5f, -3, 1, -1, 0.5f, -6, 3}, {0.5f, 1, 4, -1, 0.5f, 8, 4},     {0.5f, 1, -4, -1, -0.5f, -8, 5},
    };
    for (const auto& k : kCases) {
        m.call.inputs[0] = floats(k[0], k[1], k[2]);
        m.run();
        for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), k[3 + n], 0);
    }
}

TEST_CASE(predicates_choose_instructions) {
    Program p;
    p.alu({{mov(x(1), lit(10.0f)), mov(y(1), lit(20.0f)), op(op2::PRED_SETGT, none(2), r(0, 0), zero()).predicates()},
           {mov(x(1), one()).when(true), mov(y(1), one()).when(false)},
           {mov(z(1), pv(0)), mov(w(1), pv(1))}});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.call.inputs[0] = floats(1);
    m.run();
    CHECK_NEAR(m.number(0, 0), 1, 0);
    CHECK_NEAR(m.number(0, 1), 20, 0);
    CHECK_NEAR(m.number(0, 2), 1, 0);
    CHECK_NEAR(m.number(0, 3), 20, 0);                                                 // who does not run leaves PV as it was
    m.call.inputs[0] = floats(-1);
    m.run();
    CHECK_NEAR(m.number(0, 0), 10, 0);
    CHECK_NEAR(m.number(0, 1), 1, 0);
}

TEST_CASE(indexed_registers) {
    Program p;
    p.alu({{op(op2::MOVA_INT, none(0), r(0, 0)), op(op2::MOVA_INT, none(1), one_int())},
           {mov(x(5), lit(50.0f)), mov(x(6), lit(60.0f)).when(true)},
           {mov(x(7), lit(70.0f))},
           {mov(x(1), relative(r(5, 0))), mov(relative(y(5)), lit(-1.0f))},
           {mov(z(1), r(6, 1)), mov(y(1), r(0, 3))}});
    p.export_pixel(0, 1);
    ShaderKey key = pixel_key(p);
    key.registers = 8;
    Machine m(key);
    for (const auto& [index, expected, moved] : {std::array<float, 3>{0, 50, 0}, std::array<float, 3>{1, 60, -1}, std::array<float, 3>{2, 70, 0}}) {
        m.call.inputs[0] = {uint32_t(index), 0, 0, bits(9)};
        m.run();
        CHECK_NEAR(m.number(0, 0), expected, 0);
        CHECK_NEAR(m.number(0, 2), moved, 0);
        CHECK_NEAR(m.number(0, 1), 9, 0);
    }
    // Behind the last register reading gives R0 and writing does nothing.
    m.call.inputs[0] = {100, 0, 0, bits(9)};
    m.run();
    CHECK_EQ(m.word(0, 0), 100u);
    CHECK_NEAR(m.number(0, 2), 0, 0);
    m.call.inputs[0] = {uint32_t(-6), 0, 0, bits(9)};
    m.run();
    CHECK_EQ(m.word(0, 0), uint32_t(-6));
}

TEST_CASE(the_address_register) {
    // Rounding, floor, whole numbers; what does not fit becomes -256. The group that sets AR does not see it yet.
    Program p;
    p.alu({{op(op2::MOVA, x(1), r(0, 0)), op(op2::MOVA_FLOOR, y(1), r(0, 0)), op(op2::MOVA_INT, z(1), r(0, 1))}, {mov(w(1), relative(c(0, 0)))}});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.file.resize(1024);
    for (uint32_t n = 0; n < 256; ++n) m.file[n * 4] = n;
    struct Case { float in; int32_t whole, rounded, floored, taken; };
    for (const Case& k : {Case{2.5f, 7, 3, 2, 7}, Case{-1.75f, 255, -2, -2, 255}, Case{300, 256, -256, -256, -256}, Case{-256, -256, -256, -256, -256}}) {
        m.call.inputs[0] = {bits(k.in), uint32_t(k.whole), 0, 0};
        m.run();
        CHECK_EQ(int32_t(m.word(0, 0)), k.rounded);
        CHECK_EQ(int32_t(m.word(0, 1)), k.floored);
        CHECK_EQ(int32_t(m.word(0, 2)), k.taken);
        CHECK_EQ(m.word(0, 3), k.rounded >= 0 ? uint32_t(k.rounded) : 0x7FFFFFFFu);    // AR.x counts from C0; before it there is nothing
    }
}

TEST_CASE(uniform_registers) {
    Program p;
    p.alu({{op(op2::ADD, x(1), c(2, 1), c(255, 3))}});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.file.resize(1024);
    m.file[9] = bits(3); m.file[1023] = bits(0.5f);
    m.run();
    CHECK_NEAR(m.number(0, 0), 3.5, 0);
    CHECK_EQ(m.program.constants.size(), size_t(1));
    CHECK(m.program.constants[0].kind == ConstantUse::UniformRegisters);
    CHECK_EQ(m.program.constants[0].bytes, 4096u);
}

TEST_CASE(windows_of_uniform_blocks) {
    Program p;
    p.alu({{mov(x(1), kc0(3, 0)), mov(y(1), kc1(20, 1)), mov(z(1), kc0(16, 0))}}, ALU, {2, 1, 1}, {9, 4, 2});
    p.alu({{mov(w(1), kc0(0, 3))}}, ALU, {9, 0, 1});                                   // another clause, another window
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    for (const uint32_t bank : {2u, 9u}) for (uint32_t n = 0; n < 1024; ++n) m.blocks[bank].push_back(bank << 16 | n);
    m.run();
    CHECK_EQ(m.word(0, 0), 2u << 16 | (16 + 3) * 4);
    CHECK_EQ(m.word(0, 1), 9u << 16 | ((64 + 20) * 4 + 1));
    CHECK_EQ(m.word(0, 2), 0x7FFFFFFFu);                                               // the window has 16 registers
    CHECK_EQ(m.word(0, 3), 9u << 16 | 3u);
    CHECK_EQ(m.program.constants.size(), size_t(2));
    for (const ConstantUse& u : m.program.constants) CHECK_EQ(u.bytes, u.index == 2 ? 32u * 16 : 96u * 16);

    Program closed;
    closed.alu({{mov(x(1), kc1(0, 0))}}, ALU, {0, 0, 1});
    refused(pixel_key(closed), "window");
}

TEST_CASE(indexed_constants) {
    Program p;
    p.alu({{op(op2::MOVA_INT, none(1), r(0, 0))}, {mov(x(1), relative(kc0(2, 0))).indexed(1), mov(y(1), relative(c(4, 0))).indexed(1)}}, ALU, {0, 1, 2});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.file.resize(1024);
    for (uint32_t n = 0; n < 1024; ++n) { m.file[n] = 0x1000 + n; m.blocks[0].push_back(n); }
    struct Case { int32_t index; uint32_t block, file; };
    for (const Case& k : {Case{0, 18 * 4, 0x1010}, Case{5, 23 * 4, 0x1024}, Case{-2, 16 * 4, 0x1008}, Case{-3, 0x7FFFFFFF, 0x1004}, Case{30, 0x7FFFFFFF, 0x1088}, Case{-5, 0x7FFFFFFF, 0x7FFFFFFF},
                          Case{252, 0x7FFFFFFF, 0x7FFFFFFF}}) {
        m.call.inputs[0] = {uint32_t(k.index), 0, 0, 0};
        m.run();
        CHECK_EQ(m.word(0, 0), k.block);
        CHECK_EQ(m.word(0, 1), k.file);
    }
}

TEST_CASE(large_blocks_become_storage_buffers) {
    Program p;
    p.alu({{mov(x(1), kc0(0, 0))}}, ALU, {0, 255, 1});
    p.export_pixel(0, 1);
    d3d11x::TranslateOptions options;
    options.max_uniform_range = 16384;
    options.first_binding = 5;
    options.descriptor_set = 1;
    Machine m(pixel_key(p), options);
    CHECK_EQ(m.program.shader.bindings.size(), size_t(1));
    CHECK(m.program.shader.bindings[0].kind == d3d11x::BindingKind::ConstantBufferStorage);
    CHECK_EQ(m.program.shader.bindings[0].binding, 5u);
    m.blocks[0].resize(4096 * 4);
    m.blocks[0][255 * 16 * 4] = 1234;
    m.run();
    CHECK_EQ(m.word(0, 0), 1234u);
}

TEST_CASE(other_operands) {
    Program p;
    p.alu({{mov(x(1), one_int()), mov(y(1), minus_one_int()), mov(z(1), half()), mov(w(1), zero())}, {mov(x(2), -one()), mov(y(2), lit(0x7FC01234u)), mov(z(2), r(0, 0))}});
    p.export_pixel(0, 1).export_pixel(1, 2);
    Machine m(pixel_key(p));
    m.call.inputs[0] = {0x7F812345, 0, 0, 0};
    m.run();
    CHECK_EQ(m.word(0, 0), 1u);
    CHECK_EQ(m.word(0, 1), 0xFFFFFFFFu);
    CHECK_EQ(m.word(0, 2), bits(0.5f));
    CHECK_EQ(m.word(0, 3), 0u);
    CHECK_EQ(m.word(1, 0), bits(-1.0f));
    CHECK_EQ(m.word(1, 1), 0x7FC01234u);                                               // the bits pass, whatever number they are
    CHECK_EQ(m.word(1, 2), 0x7F812345u);
}

TEST_MAIN_BEGIN
    RUN(a_group_reads_before_it_writes);
    RUN(results_of_the_group_before);
    RUN(the_scalar_unit_writes_last);
    RUN(modifiers);
    RUN(reductions);
    RUN(faces_of_a_cube);
    RUN(predicates_choose_instructions);
    RUN(indexed_registers);
    RUN(the_address_register);
    RUN(uniform_registers);
    RUN(windows_of_uniform_blocks);
    RUN(indexed_constants);
    RUN(large_blocks_become_storage_buffers);
    RUN(other_operands);
TEST_MAIN_END
