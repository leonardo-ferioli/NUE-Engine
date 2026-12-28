// Every instruction on numbers, by its results: floats of single precision, integers that go round, bits, comparisons, conversions.
#include "kit.hpp"

#include <limits>

using namespace kit;

static constexpr float kInf = std::numeric_limits<float>::infinity(), kNan = std::numeric_limits<float>::quiet_NaN();
static constexpr int32_t kLowest = std::numeric_limits<int32_t>::min(), kHighest = std::numeric_limits<int32_t>::max();

TEST_CASE(floats_round_once) {
    GIVES(OpFAdd, F(4, -1.5, 0.25), F(1, 2.5, 0), F(3, -4, 0.25));
    GIVES(OpFSub, F(-2, 6.5), F(1, 2.5), F(3, -4));
    GIVES(OpFMul, F(3, -10, 0, 1), F(1, 2.5, 0, -1), F(3, -4, 7, -1));
    GIVES(OpFDiv, F(0.5, -4), F(1, 10), F(2, -2.5));
    GIVES(OpFNegate, F(-1, 0.5, kInf), F(1, -0.5, -kInf));
    // Single precision, each operation by itself: 2^24 + 1 is not there, and a third is the nearest one.
    GIVES(OpFAdd, F(16777216.0f), F(16777216.0f), F(1));
    CHECK(gives({OpFDiv, 0}, Value{'f', {0x3eaaaaab}}, {F(1), F(3)}));
    CHECK(gives({OpFMul, 0}, Value{'f', {0x3dcccccd}}, {F(0.1f), F(1)}));
    CHECK(gives({OpFAdd, 0}, Value{'f', {0x00000003}}, {Value{'f', {0x00000001}}, Value{'f', {0x00000002}}}));      // denormals are kept
    CHECK(gives({OpFMul, 0}, Value{'f', {0x80000000}}, {F(0), F(-1)}));
    GIVES(OpFDiv, F(kInf, -kInf, kNan), F(1, -1, 0), F(0, 0, 0));
    GIVES(OpFSub, F(kNan), F(kInf), F(kInf));
    GIVES(OpFRem, F(1, -1, 1, -1), F(5, -5, 5, -5), F(2, 2, -2, -2));       // the sign of the dividend
    GIVES(OpFMod, F(1, 1, -1, -1), F(5, -5, 5, -5), F(2, 2, -2, -2));       // of the divisor
    GIVES(OpFMod, F(0.75, 0), F(-0.25, 4), F(1, 2));
    GIVES(OpVectorTimesScalar, F(2, -4, 1), F(4, -8, 2), F(0.5));
    GIVES(OpDot, F(32), F(1, 2, 3), F(4, 5, 6));
    GIVES(OpDot, F(-1), F(1, 2), F(3, -2));
    // The sum goes from the first component to the last: here the 1 is lost when it comes second, and would not be if it came last.
    GIVES(OpDot, F(0), F(1e8f, 1, -1e8f), F(1, 1, 1));
}

// A product and a sum are two roundings: a fused instruction would leave -2^-46 here, or on ARM64 where a compiler makes one of them.
TEST_CASE(nothing_is_fused) {
    Shader s;
    const Id t = s.t_float(), x = s.f32(1 + 0x1p-23f), y = s.f32(1 - 0x1p-23f);
    s.give(0, s.op_id(OpFSub, t, {s.op_id(OpFMul, t, {x, y}), s.f32(1)}), F(0));
    Invocation io;
    CHECK(run(s.done(), io) && same(F(0), io.outputs[0], "x * y - 1"));
    GIVES(OpDot, F(0), F(1 + 0x1p-23f, 1), F(1 - 0x1p-23f, -1));
    GLSL(GFma, F(-0x1p-46f), F(1 + 0x1p-23f), F(1 - 0x1p-23f), F(-1));      // the one that is fused by its name
}

TEST_CASE(integers_go_round) {
    GIVES(OpIAdd, U(0, 0x80000000u, 5), U(0xffffffffu, 0x7fffffffu, 2), U(1, 1, 3));
    GIVES(OpISub, U(0xffffffffu, 3), U(0, 5), U(1, 2));
    GIVES(OpIMul, U(0, 0xfffffffeu, 12), U(0x80000000u, 0xffffffffu, 3), U(2, 2, 4));
    GIVES(OpIMul, I(-6, 1), I(2, -1), I(-3, -1));
    GIVES(OpIAdd, I(kLowest), I(kHighest), I(1));
    GIVES(OpIAdd, I(1), U(2), I(-1));                                      // the operands may differ in their sign
    GIVES(OpSNegate, I(-5, 5, 0, kLowest), I(5, -5, 0, kLowest));
    GIVES(OpUDiv, U(3, 0x7fffffffu), U(7, 0xffffffffu), U(2, 2));
    GIVES(OpUMod, U(1, 0), U(7, 6), U(2, 3));
    GIVES(OpSDiv, I(-3, -3, 3, 3), I(7, -7, 7, -7), I(-2, 2, 2, -2));       // towards 0
    GIVES(OpSRem, I(1, -1, 1, -1), I(7, -7, 7, -7), I(-2, 2, 2, -2));
    GIVES(OpSMod, I(-1, 1, 1, -1), I(7, -7, 7, -7), I(-2, 2, 2, -2));
    GIVES(OpSMod, I(0, 0), I(6, -6), I(-3, 3));
    GIVES(OpNot, U(0xffffffffu, 0x0f0f0f0fu), U(0, 0xf0f0f0f0u));
    GIVES(OpBitwiseAnd, U(0x0c), U(0x3c), U(0x0f));
    GIVES(OpBitwiseOr, U(0x3f), U(0x3c), U(0x0f));
    GIVES(OpBitwiseXor, U(0x33), U(0x3c), U(0x0f));
    GIVES(OpShiftLeftLogical, U(0x80000000u, 2, 1), U(1, 1, 1), U(31, 1, 0));
    GIVES(OpShiftRightLogical, U(1, 0x40000000u), U(0x80000000u, 0x80000000u), U(31, 1));
    GIVES(OpShiftRightArithmetic, I(-1, -4, 4), I(kLowest, -8, 8), U(31, 1, 1));
    GIVES(OpShiftRightLogical, I(0x7fffffff), I(-1), U(1));                // zeros come in whatever the sign of the type
}

// Where SPIR-V says that the result is undefined, the run goes on and says so.
TEST_CASE(undefined_results_are_told) {
    const auto told = [](Operation o, const Value& wanted, const std::vector<Value>& operands, const char* text) {
        std::vector<std::string> undefined;
        return gives(o, wanted, operands, 0, &undefined) && undefined.size() == 1 && has(undefined[0], text);
    };
    CHECK(told({OpUDiv, 0}, U(0xffffffffu), {U(7), U(0)}, "OpUDiv: by 0"));
    CHECK(told({OpUMod, 0}, U(0xffffffffu, 1), {U(7, 7), U(0, 2)}, "OpUMod: by 0"));
    CHECK(told({OpSDiv, 0}, I(kLowest), {I(kLowest), I(-1)}, "OpSDiv: -2147483648 by -1"));
    CHECK(told({OpSRem, 0}, I(0), {I(kLowest), I(-1)}, "OpSRem"));
    CHECK(told({OpShiftLeftLogical, 0}, U(2), {U(1), U(33)}, "OpShiftLeftLogical: by 33"));
    CHECK(told({OpConvertFToU, 0}, U(0, 3), {F(-2, 3.5)}, "OpConvertFToU: -2"));
    CHECK(told({OpConvertFToU, 0}, U(0xffffffffu), {F(4294967296.0f)}, "does not fit"));
    CHECK(told({OpConvertFToS, 0}, I(kHighest), {F(2147483648.0f)}, "does not fit"));
    CHECK(told({OpConvertFToS, 0}, I(0), {F(kNan)}, "does not fit"));
    CHECK(told({OpBitFieldUExtract, 0}, U(0xf), {U(0xf0000000u), U(28), U(8)}, "8 bits from bit 28 on"));
    CHECK(told({OpVectorExtractDynamic, 0}, F(0), {F(1, 2), U(2)}, "component 2"));
    CHECK(told({OpExtInst, GPow}, F(kNan), {F(-1), F(2)}, "to the power of"));
    CHECK(told({OpExtInst, GNormalize}, F(kNan, kNan), {F(0, 0)}, "length 0"));
}

TEST_CASE(fields_and_counts) {
    GIVES(OpBitFieldInsert, U(0xffff5affu), U(0xffffffffu), U(0x5a), U(8), U(8));
    GIVES(OpBitFieldInsert, U(0x12345678u, 0xff), U(0, 1), U(0x12345678u, 0xff), U(0), U(32));
    GIVES(OpBitFieldInsert, U(7), U(7), U(0xff), U(3), U(0));
    GIVES(OpBitFieldUExtract, U(0x5a, 0), U(0x12345a78u, 0xffu), U(8), U(8));
    GIVES(OpBitFieldUExtract, U(0), U(0xffffffffu), U(32), U(0));
    GIVES(OpBitFieldSExtract, I(-1, 0x7f), I(0xff00, 0x7f00), U(8), U(8));
    GIVES(OpBitFieldSExtract, I(-1), I(-1), U(0), U(32));
    GIVES(OpBitReverse, U(0x80000000u, 0x0000000fu), U(1, 0xf0000000u));
    GIVES(OpBitCount, U(0, 32, 9), U(0, 0xffffffffu, 0x80112233u));
}

TEST_CASE(conversions) {
    GIVES(OpConvertFToS, I(2, -2, 0, kLowest), F(2.9f, -2.9f, -0.5f, -2147483648.0f));
    GIVES(OpConvertFToU, U(2, 0, 4294967040u), F(2.9f, -0.9f, 4294967040.0f));
    GIVES(OpConvertSToF, F(-3, 16777216.0f, 16777220.0f), I(-3, 16777217, 16777219));      // to the nearest, the even one of two
    GIVES(OpConvertUToF, F(4294967296.0f, 3), U(0xffffffffu, 3));
    GIVES(OpBitcast, U(0x3f800000u, 0x80000000u), F(1, -0.0f));
    GIVES(OpBitcast, F(1), I(0x3f800000));
    GIVES(OpQuantizeToF16, F(1, 0.0999755859375, kInf, -0.0f), F(1.0001f, 0.1f, 65520, -1e-6f));
    GIVES(OpQuantizeToF16, F(65504, 6.103515625e-05, 0, kNan), F(65519, 6.103515625e-05, 6.0e-05f, kNan));
}

// The low word, and the carry, the borrow or the high word.
TEST_CASE(results_of_two_words) {
    const auto wide = [](uint32_t op, const Value& low, const Value& high, const Value& a, const Value& b) {
        Shader s;
        const Id part = s.type_of(low), both = s.type(OpTypeStruct, {part, part}), r = s.op_id(op, both, {s.make(a), s.make(b)});
        s.give(0, s.op_id(OpCompositeExtract, part, {r, 0}), low);
        s.give(1, s.op_id(OpCompositeExtract, part, {r, 1}), high);
        Invocation io;
        return run(s.done(), io) && same(low, io.outputs[0], isa::op_name(op) + ", low") && same(high, io.outputs[1], isa::op_name(op) + ", high");
    };
    CHECK(wide(OpIAddCarry, U(0, 5), U(1, 0), U(0xffffffffu, 2), U(1, 3)));
    CHECK(wide(OpIAddCarry, U(0xfffffffeu), U(1), U(0xffffffffu), U(0xffffffffu)));
    CHECK(wide(OpISubBorrow, U(0xffffffffu, 1, 0), U(1, 0, 0), U(1, 3, 4), U(2, 2, 4)));
    CHECK(wide(OpUMulExtended, U(1, 6), U(0xfffffffeu, 0), U(0xffffffffu, 2), U(0xffffffffu, 3)));
    CHECK(wide(OpSMulExtended, I(1, -6, 0), I(0, -1, 0x40000000), I(-1, 2, kLowest), I(-1, -3, kLowest)));
}

TEST_CASE(comparisons) {
    GIVES(OpIEqual, B(1, 0), I(-1, 2), U(0xffffffffu, 3));
    GIVES(OpINotEqual, B(0, 1), U(1, 2), U(1, 3));
    GIVES(OpULessThan, B(0, 1, 0), U(0xffffffffu, 1, 2), U(1, 2, 2));
    GIVES(OpULessThanEqual, B(0, 1, 1), U(0xffffffffu, 1, 2), U(1, 2, 2));
    GIVES(OpUGreaterThan, B(1, 0, 0), U(0xffffffffu, 1, 2), U(1, 2, 2));
    GIVES(OpUGreaterThanEqual, B(1, 0, 1), U(0xffffffffu, 1, 2), U(1, 2, 2));
    GIVES(OpSLessThan, B(1, 1, 0), I(-1, 1, 2), I(1, 2, 2));
    GIVES(OpSLessThanEqual, B(1, 1, 1), I(-1, 1, 2), I(1, 2, 2));
    GIVES(OpSGreaterThan, B(0, 0, 0), I(-1, 1, 2), I(1, 2, 2));
    GIVES(OpSGreaterThanEqual, B(0, 0, 1), I(-1, 1, 2), I(1, 2, 2));
    // With a number, with an equal one, and with what is none: ordered comparisons are false there, unordered ones true.
    const Value a = F(1, 2, 3, kNan), b = F(2, 2, 2, 1);
    GIVES(OpFOrdEqual, B(0, 1, 0, 0), a, b);
    GIVES(OpFUnordEqual, B(0, 1, 0, 1), a, b);
    GIVES(OpFOrdNotEqual, B(1, 0, 1, 0), a, b);
    GIVES(OpFUnordNotEqual, B(1, 0, 1, 1), a, b);
    GIVES(OpFOrdLessThan, B(1, 0, 0, 0), a, b);
    GIVES(OpFUnordLessThan, B(1, 0, 0, 1), a, b);
    GIVES(OpFOrdGreaterThan, B(0, 0, 1, 0), a, b);
    GIVES(OpFUnordGreaterThan, B(0, 0, 1, 1), a, b);
    GIVES(OpFOrdLessThanEqual, B(1, 1, 0, 0), a, b);
    GIVES(OpFUnordLessThanEqual, B(1, 1, 0, 1), a, b);
    GIVES(OpFOrdGreaterThanEqual, B(0, 1, 1, 0), a, b);
    GIVES(OpFUnordGreaterThanEqual, B(0, 1, 1, 1), a, b);
    GIVES(OpFOrdEqual, B(1), F(0), F(-0.0f));
    GIVES(OpIsNan, B(0, 1, 0), F(1, kNan, kInf));
    GIVES(OpIsInf, B(0, 0, 1, 1), F(1, kNan, kInf, -kInf));
}

TEST_CASE(bools_and_choices) {
    const Value a = B(0, 0, 1, 1), b = B(0, 1, 0, 1);
    GIVES(OpLogicalAnd, B(0, 0, 0, 1), a, b);
    GIVES(OpLogicalOr, B(0, 1, 1, 1), a, b);
    GIVES(OpLogicalEqual, B(1, 0, 0, 1), a, b);
    GIVES(OpLogicalNotEqual, B(0, 1, 1, 0), a, b);
    GIVES(OpLogicalNot, B(1, 1, 0, 0), a);
    GIVES(OpAny, B(1), B(0, 1, 0));
    GIVES(OpAny, B(0), B(0, 0));
    GIVES(OpAll, B(1), B(1, 1));
    GIVES(OpAll, B(0), B(1, 1, 0));
    GIVES(OpSelect, F(1, 20), B(1, 0), F(1, 2), F(10, 20));
    GIVES(OpSelect, U(9), B(0), U(8), U(9));
}

TEST_MAIN_BEGIN
RUN(floats_round_once);
RUN(nothing_is_fused);
RUN(integers_go_round);
RUN(undefined_results_are_told);
RUN(fields_and_counts);
RUN(conversions);
RUN(results_of_two_words);
RUN(comparisons);
RUN(bools_and_choices);
TEST_MAIN_END
