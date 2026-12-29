// The scratch buffer: registers that a program puts away and takes back, at places that are fixed or found at run time.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;

TEST_CASE(away_and_back) {
    Program p;
    p.memory(SCRATCH, 5, 0, 15, 2, 127, 4, 0);                                         // R0, R1 to 5, 6
    p.alu({{mov(x(0), zero()), mov(y(0), zero()), mov(z(0), zero()), mov(w(0), zero())}, {mov(x(1), zero())}});
    Mem a, b;
    a.base = 5; a.target = 2; a.burst = 2;
    b.base = 6; b.target = 4; b.select = {3, 4, 7, 5};                                 // w, 0, nothing, 1
    p.mem({a, b}).export_pixel(0, 2).export_pixel(1, 3).export_pixel(2, 4);
    Machine m(pixel_key(p, 2));
    m.call.inputs[0] = floats(1, 2, 3, 4);
    m.call.inputs[1] = {5, 0x7F812345, 0xFFFFFFFF, 8};                                 // the bits, whatever they mean
    m.run();
    for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), n + 1, 0);
    CHECK_EQ(m.word(1, 0), 5u);
    CHECK_EQ(m.word(1, 1), 0x7F812345u);
    CHECK_EQ(m.word(1, 2), 0xFFFFFFFFu);
    CHECK_EQ(m.word(1, 3), 8u);
    CHECK_EQ(m.word(2, 0), 8u);
    CHECK_EQ(m.word(2, 1), 0u);
    CHECK_EQ(m.word(2, 2), 0u);
    CHECK_EQ(m.word(2, 3), bits(1));
}

TEST_CASE(places_found_at_run_time) {
    // An array of four at 3: a loop fills it with squares, then one is read. Behind its end nothing is written, and reading gives 0.
    Program p;
    p.memory(SCRATCH, 0, 0, 1);                                                        // something in front of it
    p.flow(LOOP_START, 6, 0, ACTIVE, 0);
    p.alu({{op(op2::MULLO_INT, x(2), r(1, 0), r(1, 0))}});
    p.memory(SCRATCH, 3, 2, 1, 1, 1, 4, 3);                                            // [3 + R1.x] = R2.x, of four
    p.alu({{op(op2::ADD_INT, x(1), r(1, 0), one_int())}});
    p.flow(LOOP_END, 2);
    Mem a, first;
    a.base = 3; a.index = 0; a.index_channel = 1; a.array_size = 4; a.format = 34; a.number = 1; a.target = 3;
    first.target = 4;
    p.mem({a, first}).export_pixel(0, 3).export_pixel(1, 4);
    Machine m(pixel_key(p));
    m.layer.loops[0] = 7 | 1u << 24;                                                   // three rounds too many
    for (const uint32_t index : {0u, 1u, 2u, 3u, 4u, 6u, 1000u, 0xFFFFFFF0u}) {
        m.call.inputs[0] = {77, index, 0, 0};
        m.run();
        CHECK_EQ(m.word(0, 0), index < 4 ? index * index : 0);
        CHECK_EQ(m.word(1, 0), 77u);
    }
}

TEST_CASE(read_by_an_export) {
    // The older way: MEM_SCRATCH with the type READ. The mask says which components come back.
    Program p;
    p.memory(SCRATCH, 1, 0);
    p.exports(SCRATCH, 2, 1, 2);
    ShaderKey k = pixel_key(p.export_pixel(0, 2));
    k.code[3] = (k.code[3] & ~0xFFFFu) | 0b1010 << 12;                                 // y and w; exports() has selections where memory has its size and mask
    k.code[2] |= 3u << 30;                                                             // elements of four words
    Machine m(k);
    m.call.inputs[0] = floats(1, 2, 3, 4);
    m.run();
    static constexpr float kExpected[4] = {0, 2, 0, 4};
    for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), kExpected[n], 0);
}

TEST_CASE(only_some_pixels_write) {
    Program p;
    p.memory(SCRATCH, 0, 0);
    p.alu({{op(op2::PRED_SETGT, none(0), r(0, 0), zero()).execute(), op(op2::ADD, y(1), r(0, 1), one())}}, PUSH_BEFORE);
    p.memory(SCRATCH, 0, 1, 2);
    p.flow(POP, 0, 1);
    Mem a;
    a.target = 2;
    p.mem({a}).export_pixel(0, 2);
    Machine m(pixel_key(p));
    for (const float v : {1.0f, -1.0f}) {
        m.call.inputs[0] = floats(v, 5, 6, 7);
        m.run();
        CHECK_NEAR(m.number(0, 0), v, 0);
        CHECK_NEAR(m.number(0, 1), v > 0 ? 6 : 5, 0);
        CHECK_NEAR(m.number(0, 3), 7, 0);
    }
}

TEST_CASE(not_translated) {
    Mem a;
    a.op = 1;
    refused(pixel_key(Program().mem({a}).export_pixel(0, 0)), "MEM_OP 1");
    a.op = 0; a.element = 1;
    refused(pixel_key(Program().mem({a}).export_pixel(0, 0)), "elements of 1 words");
    refused(pixel_key(Program().memory(SCRATCH, 0, 0, 15, 1, 127, 1).export_pixel(0, 0)), "elements of 1 words");
    refused(pixel_key(Program().memory(SCRATCH, 8000, 0).export_pixel(0, 0)), "8001 vec4s");
}

TEST_MAIN_BEGIN
    RUN(away_and_back);
    RUN(places_found_at_run_time);
    RUN(read_by_an_export);
    RUN(only_some_pixels_write);
    RUN(not_translated);
TEST_MAIN_END
