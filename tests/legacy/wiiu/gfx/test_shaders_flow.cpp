// Control flow: conditions with their stack, loops, jumps on boolean constants, subroutines, pixels that are thrown away. Each program is compared with the same thing in C++.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;

static uint32_t loop_constant(uint32_t count, uint32_t first = 0, int32_t step = 1) { return count | first << 12 | uint32_t(step) << 24; }
// "Pixels whose R0.<channel> is greater than `limit` go on": the test at the start of an IF.
static Group greater(uint32_t channel, float limit) { return {op(op2::PRED_SETGT, none(0), r(0, channel), lit(limit)).execute().predicates()}; }

TEST_CASE(a_condition) {
    Program p;
    p.alu({{mov(x(1), one())}});
    p.alu({greater(0, 0)}, PUSH_BEFORE);
    p.flow(JUMP, 4, 1);
    p.alu({{mov(x(1), lit(2.0f))}}, POP_AFTER);
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    for (const float v : {1.0f, -1.0f}) {
        m.call.inputs[0] = floats(v);
        m.run();
        CHECK_NEAR(m.number(0, 0), v > 0 ? 2 : 1, 0);
    }
}

TEST_CASE(both_sides_of_nested_conditions) {
    // if (a > 0) { r = 1; if (b > 0) r += 10; else r += 20; r += 100; } else { r = 2; if (b > 0) r += 30; } r += 1000;
    const auto add = [](float v) { return Group{op(op2::ADD, x(1), r(1, 0), lit(v))}; };
    Program p;
    p.alu({greater(0, 0)}, PUSH_BEFORE);
    p.alu({{mov(x(1), one())}});
    p.alu({greater(1, 0)}, PUSH_BEFORE);
    p.alu({add(10)});
    p.flow(ELSE, p.here() + 2, 0);
    p.alu({add(20)}, POP_AFTER);
    p.alu({add(100)});
    p.flow(ELSE, 12, 0);
    p.alu({{mov(x(1), lit(2.0f))}});
    p.alu({greater(1, 0)}, PUSH_BEFORE);
    p.alu({add(30)}, POP2_AFTER);
    p.alu({add(1000)});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    for (const float a : {1.0f, -1.0f}) for (const float b : {1.0f, -1.0f}) {
        m.call.inputs[0] = floats(a, b);
        m.run();
        const float expected = (a > 0 ? 101 + (b > 0 ? 10 : 20) : 2 + (b > 0 ? 30 : 0)) + 1000.0f;
        CHECK_NEAR(m.number(0, 0), expected, 0);
    }
}

TEST_CASE(stack_operations) {
    // PUSH and POP with a boolean constant, POP_PUSH, ELSE that pops first, ALU_ELSE_AFTER.
    Program p;
    p.flow(PUSH, 0, 0, WHEN, 3).alu({{mov(x(1), one())}}).flow(POP, 0, 1);
    p.flow(PUSH, 0, 0, UNLESS, 3).alu({{mov(y(1), one())}}).flow(POP_PUSH, 0, 1, WHEN, 4).alu({{mov(z(1), one())}}).flow(ELSE, 0, 0).alu({{mov(w(1), one())}}).flow(POP, 0, 1);
    p.alu({greater(0, 0)}, ELSE_AFTER).alu({{mov(x(2), one())}}).flow(ELSE, 0, 0).alu({{mov(y(2), one())}}, POP_AFTER);
    p.export_pixel(0, 1).export_pixel(1, 2);
    Machine m(pixel_key(p));
    for (uint32_t constants = 0; constants < 4; ++constants) {
        for (const float v : {1.0f, -1.0f}) {
            m.layer.booleans = constants << 3;
            m.call.inputs[0] = floats(v);
            m.run();
            const bool three = constants & 1, four = constants & 2;
            CHECK_NEAR(m.number(0, 0), three, 0);
            CHECK_NEAR(m.number(0, 1), !three, 0);
            CHECK_NEAR(m.number(0, 2), four, 0);
            CHECK_NEAR(m.number(0, 3), !four, 0);
            CHECK_NEAR(m.number(1, 0), !(v > 0), 0);
            CHECK_NEAR(m.number(1, 1), v > 0, 0);
        }
    }
}

TEST_CASE(a_loop_with_a_break_inside_of_a_condition) {
    // for (aL = 2, n = count; n; --n, aL += 3) { r += aL; if (r > limit) break; r2 += 1; }
    Program p;
    p.flow(LOOP_START, 6, 0, ACTIVE, 7);
    p.alu({{op(op2::ADD, x(1), r(1, 0), one())}, {op(op2::ADD, z(1), r(1, 2), relative(c(0, 0))).indexed(4)}});
    p.alu({{op(op2::PRED_SETGT, none(0), r(1, 2), r(0, 0)).execute().predicates()}}, PUSH_BEFORE);
    p.flow(LOOP_BREAK, 6);
    p.flow(POP, 0, 1);
    p.alu({{op(op2::ADD, y(1), r(1, 1), one())}});
    p.flow(LOOP_END, 1);
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.file.resize(1024);
    for (uint32_t n = 0; n < 256; ++n) m.file[n * 4] = bits(float(n));
    for (const uint32_t count : {0u, 1u, 5u, 12u}) for (const float limit : {0.0f, 10.0f, 1000.0f}) {
        m.layer.loops[7] = loop_constant(count, 2, 3);
        m.call.inputs[0] = floats(limit);
        m.run();
        float rounds = 0, sum = 0, whole = 0;
        for (uint32_t n = count, index = 2; n; --n, index += 3) { ++rounds; sum += float(index); if (sum > limit) break; ++whole; }
        CHECK_NEAR(m.number(0, 0), rounds, 0);
        CHECK_NEAR(m.number(0, 1), whole, 0);
        CHECK_NEAR(m.number(0, 2), sum, 0);
    }
}

TEST_CASE(loops_inside_of_loops) {
    // The inner one skips odd rounds with a continue, and the outer one stops by a break clause; aL goes down in the inner one.
    // for (i = 0; i < 4; ++i) { for (n = 6; n; --n, aL -= 2) { k += 1; if (fract(k / 2) != 0) continue; s += aL; } t += aL_outer; if (!(t < limit)) break; }
    Program p;
    p.flow(LOOP_START, 9, 0, ACTIVE, 0);
    p.flow(LOOP_START, 7, 0, ACTIVE, 1);
    p.alu({{op(op2::ADD, x(1), r(1, 0), one())}, {op(op2::MUL, none(0), r(1, 0), half())}, {op(op2::FRACT, none(0), pv(0))}});
    p.alu({{op(op2::MUL, none(0), r(1, 0), half())}, {op(op2::FRACT, none(0), pv(0))}, {op(op2::PRED_SETE, none(0), pv(0), zero()).execute()}}, CONTINUE_CLAUSE);
    p.alu({{op(op2::ADD, y(1), r(1, 1), relative(c(0, 0))).indexed(4)}});
    p.flow(LOOP_END, 2);
    p.alu({{op(op2::ADD, z(1), r(1, 2), relative(c(0, 0))).indexed(4)}, {op(op2::PRED_SETGT, none(0), r(0, 0), r(1, 2)).execute()}}, BREAK_CLAUSE);
    p.flow(LOOP_END, 1);
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.file.resize(1024);
    for (uint32_t n = 0; n < 256; ++n) m.file[n * 4] = bits(float(n));
    m.layer.loops[0] = loop_constant(4, 1, 1);
    m.layer.loops[1] = loop_constant(6, 20, -2);
    for (const float limit : {0.0f, 3.5f, 100.0f}) {
        m.call.inputs[0] = floats(limit);
        m.run();
        float k = 0, s = 0, t = 0;
        for (int i = 0, outer = 1; i < 4; ++i, ++outer) {
            for (int n = 6, inner = 20; n; --n, inner -= 2) { k += 1; if (int(k) % 2) continue; s += float(inner); }
            t += float(outer);
            if (!(limit > t)) break;
        }
        CHECK_NEAR(m.number(0, 0), k, 0);
        CHECK_NEAR(m.number(0, 1), s, 0);
        CHECK_NEAR(m.number(0, 2), t, 0);
    }
}

TEST_CASE(loops_without_an_index_and_without_a_count) {
    // LOOP_START_NO_AL leaves the outer aL alone; LOOP_START_DX10 goes on until a break.
    Program p;
    p.flow(LOOP_START, 5, 0, ACTIVE, 0);
    p.flow(LOOP_START_NO_AL, 4, 0, ACTIVE, 1);
    p.alu({{op(op2::ADD, x(1), r(1, 0), relative(c(0, 0))).indexed(4)}});
    p.flow(LOOP_END, 2);
    p.flow(LOOP_END, 1);
    p.flow(LOOP_START_DX10, 9);
    p.alu({{op(op2::ADD, y(1), r(1, 1), one())}, {op(op2::PRED_SETGE, none(0), r(0, 0), r(1, 1)).execute()}}, PUSH_BEFORE);
    p.flow(ELSE, 0, 0).flow(LOOP_BREAK, 11).flow(POP, 0, 1);
    p.flow(LOOP_END, 6);
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.file.resize(1024);
    for (uint32_t n = 0; n < 256; ++n) m.file[n * 4] = bits(float(n));
    m.layer.loops[0] = loop_constant(3, 10, 10);
    m.layer.loops[1] = loop_constant(2, 100, 1);
    m.call.inputs[0] = floats(4.5f);
    m.run();
    CHECK_NEAR(m.number(0, 0), 120, 0);
    CHECK_NEAR(m.number(0, 1), 5, 0);
}

TEST_CASE(continue_as_an_instruction_of_its_own) {
    // for (n = 5; n; --n, ++aL) { x += 1; if (x > limit) { y += 1; continue; } z += aL; } and what follows END_PROGRAM does not run.
    Program p;
    p.flow(LOOP_START, 7, 0, ACTIVE, 3);
    p.alu({{op(op2::ADD, x(1), r(1, 0), one())}});
    p.alu({{op(op2::PRED_SETGT, none(0), r(1, 0), r(0, 0)).execute()}}, PUSH_BEFORE);
    p.alu({{op(op2::ADD, y(1), r(1, 1), one())}});
    p.flow(LOOP_CONTINUE, 7).flow(POP, 0, 1);
    p.alu({{op(op2::ADD, z(1), r(1, 2), relative(c(0, 0))).indexed(4)}});
    p.flow(LOOP_END, 1);
    p.flow(26).export_pixel(0, 1).flow(25);                                            // WAIT_ACK, END_PROGRAM
    p.alu({{mov(x(1), zero())}}).export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.file.resize(1024);
    for (uint32_t n = 0; n < 256; ++n) m.file[n * 4] = bits(float(n));
    m.layer.loops[3] = loop_constant(5, 4, 1);
    for (const float limit : {0.0f, 2.0f, 9.0f}) {
        m.call.inputs[0] = floats(limit);
        m.run();
        float rounds = 0, skipped = 0, sum = 0;
        for (uint32_t n = 5, index = 4; n; --n, ++index) { ++rounds; if (rounds > limit) { ++skipped; continue; } sum += float(index); }
        CHECK_NEAR(m.number(0, 0), rounds, 0);
        CHECK_NEAR(m.number(0, 1), skipped, 0);
        CHECK_NEAR(m.number(0, 2), sum, 0);
    }
}

TEST_CASE(a_loop_that_only_some_enter) {
    Program p;
    p.alu({greater(0, 0)}, PUSH_BEFORE);
    p.flow(LOOP_START, 4, 0, ACTIVE, 0);
    p.alu({{op(op2::ADD, x(1), r(1, 0), one())}});
    p.flow(LOOP_END, 2);
    p.flow(ELSE, 0, 0);
    p.alu({{mov(y(1), one())}}, POP_AFTER);
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    m.layer.loops[0] = loop_constant(5);
    for (const float v : {1.0f, -1.0f}) {
        m.call.inputs[0] = floats(v);
        m.run();
        CHECK_NEAR(m.number(0, 0), v > 0 ? 5 : 0, 0);
        CHECK_NEAR(m.number(0, 1), v > 0 ? 0 : 1, 0);
    }
}

TEST_CASE(jumps_on_a_boolean) {
    // if (!b5) goto other (which pops); x = 1; pop; goto end; other: y = 1
    Program p;
    p.flow(PUSH);
    p.flow(JUMP, 4, 1, WHEN, 5);
    p.alu({{mov(x(1), one())}});
    p.flow(POP, 0, 1);
    p.flow(JUMP, 6, 0, UNLESS, 5);
    p.alu({{mov(y(1), one())}});
    p.export_pixel(0, 1);
    Machine m(pixel_key(p));
    for (const bool b : {false, true}) {
        m.layer.booleans = b ? 1u << 5 : 0;
        m.run();
        CHECK_NEAR(m.number(0, 0), b, 0);
        CHECK_NEAR(m.number(0, 1), !b, 0);
    }
    // POP_JUMP pops for everybody, and only then jumps.
    Program both;
    both.alu({greater(0, 0)}, PUSH_BEFORE).alu({{mov(z(1), one())}}).flow(POP_JUMP, 4, 1, WHEN, 5).alu({{mov(x(1), one())}}).alu({{mov(y(1), one())}}).export_pixel(0, 1);
    Machine popped(pixel_key(both));
    for (const bool b : {false, true}) for (const float v : {1.0f, -1.0f}) {
        popped.layer.booleans = b ? 1u << 5 : 0;
        popped.call.inputs[0] = floats(v);
        popped.run();
        CHECK_NEAR(popped.number(0, 0), b, 0);
        CHECK_NEAR(popped.number(0, 1), 1, 0);
        CHECK_NEAR(popped.number(0, 2), v > 0, 0);
    }
    Program always;                                                                    // a condition that nobody passes jumps
    always.flow(JUMP, 2, 0, NEVER).alu({{mov(x(1), one())}}).export_pixel(0, 1);
    Machine n(pixel_key(always));
    n.run();
    CHECK_NEAR(n.number(0, 0), 0, 0);
}

TEST_CASE(subroutines) {
    // Called twice, once only by some; it returns early for those whose R0.y is greater than 0, out of a loop.
    Program p;
    p.flow(CALL, 0);
    p.alu({greater(0, 0)}, PUSH_BEFORE);
    p.flow(CALL, 0);
    p.flow(POP, 0, 1);
    p.export_pixel(0, 1).end();
    const uint32_t start = p.here();
    p.target(0, start).target(2, start);
    p.alu({{op(op2::ADD, x(1), r(1, 0), one())}});
    p.flow(LOOP_START, start + 7, 0, ACTIVE, 2);
    p.alu({{op(op2::ADD, y(1), r(1, 1), one())}});
    p.alu({greater(1, 0)}, PUSH_BEFORE);
    p.flow(RETURN, 0, 0, WHEN, 1);
    p.flow(POP, 0, 1);
    p.flow(LOOP_END, start + 2);
    p.alu({{op(op2::ADD, z(1), r(1, 2), one())}});
    p.flow(RETURN);
    Machine m(pixel_key(p));
    m.layer.loops[2] = loop_constant(3);
    for (const bool b : {false, true}) for (const float again : {1.0f, -1.0f}) for (const float early : {1.0f, -1.0f}) {
        m.layer.booleans = b ? 2 : 0;
        m.call.inputs[0] = floats(again, early);
        m.run();
        const float calls = again > 0 ? 2 : 1;
        const bool returns = b && early > 0;
        CHECK_NEAR(m.number(0, 0), calls, 0);
        CHECK_NEAR(m.number(0, 1), calls * (returns ? 1 : 3), 0);
        CHECK_NEAR(m.number(0, 2), returns ? 0 : calls, 0);
    }
    Program itself;
    itself.flow(CALL, 2).export_pixel(0, 0).end();
    itself.flow(CALL, 2).flow(RETURN);
    refused(pixel_key(itself), "calls itself");
}

TEST_CASE(discarded_pixels) {
    const struct { uint32_t code; bool (*gone)(float); } kTests[] = {
        {op2::KILLGT, [](float v) { return v > 0; }}, {op2::KILLGE, [](float v) { return v >= 0; }}, {op2::KILLE, [](float v) { return v == 0; }}, {op2::KILLNE, [](float v) { return v != 0; }},
        {op2::KILLGT_INT, [](float v) { return int32_t(bits(v)) > 0; }}, {op2::KILLE_INT, [](float v) { return bits(v) == 0; }}, {op2::KILLGE_UINT, [](float) { return true; }},
        {op2::KILLNE_INT, [](float v) { return bits(v) != 0; }}, {op2::KILLGE_INT, [](float v) { return int32_t(bits(v)) >= 0; }}, {op2::KILLGT_UINT, [](float v) { return bits(v) > 0; }},
    };
    for (const auto& t : kTests) {
        Program p;
        p.alu({{op(t.code, none(0), r(0, 0), zero())}});
        p.export_pixel(0, 0);
        Machine m(pixel_key(p));
        CHECK(m.program.shader.uses_discard);
        for (const float v : {1.0f, 0.0f, -1.0f}) {
            m.call.inputs[0] = floats(v);
            m.run();
            CHECK_EQ(m.call.discarded, t.gone(v));
        }
    }
    // Inside of a condition, and as an instruction of control flow.
    Program p;
    p.alu({greater(0, 0)}, PUSH_BEFORE);
    p.flow(KILL);
    p.flow(ELSE, 0, 0);
    p.alu({{op(op2::KILLGT, none(0), r(0, 1), zero())}}, POP_AFTER);
    p.export_pixel(0, 0);
    Machine m(pixel_key(p));
    for (const float a : {1.0f, -1.0f}) for (const float b : {1.0f, -1.0f}) {
        m.call.inputs[0] = floats(a, b);
        m.run();
        CHECK_EQ(m.call.discarded, a > 0 || b > 0);
    }
}

TEST_CASE(broken_flow) {
    refused(pixel_key(Program().flow(POP, 0, 1).export_pixel(0, 0)), "POP");
    refused(pixel_key(Program().flow(ELSE).export_pixel(0, 0)), "ELSE");
    refused(pixel_key(Program().flow(LOOP_BREAK).export_pixel(0, 0)), "LOOP_BREAK");
    refused(pixel_key(Program().flow(LOOP_START).export_pixel(0, 0)), "LOOP_END");
    refused(pixel_key(Program().flow(LOOP_END).export_pixel(0, 0)), "LOOP_START");
    refused(pixel_key(Program().flow(LOOP_START).flow(PUSH).flow(LOOP_END).export_pixel(0, 0)), "depths");
    refused(pixel_key(Program().flow(PUSH_ELSE).export_pixel(0, 0)), "PUSH_ELSE");
    refused(pixel_key(Program().flow(LOOP_START).flow(JUMP, 3, 0, WHEN).flow(LOOP_END).export_pixel(0, 0)), "jump out of its loop");
    refused(pixel_key(Program().alu({greater(0, 0)}, BREAK_CLAUSE).export_pixel(0, 0)), "outside of a loop");
}

TEST_MAIN_BEGIN
    RUN(a_condition);
    RUN(both_sides_of_nested_conditions);
    RUN(stack_operations);
    RUN(a_loop_with_a_break_inside_of_a_condition);
    RUN(loops_inside_of_loops);
    RUN(loops_without_an_index_and_without_a_count);
    RUN(continue_as_an_instruction_of_its_own);
    RUN(a_loop_that_only_some_enter);
    RUN(jumps_on_a_boolean);
    RUN(subroutines);
    RUN(discarded_pixels);
    RUN(broken_flow);
TEST_MAIN_END
