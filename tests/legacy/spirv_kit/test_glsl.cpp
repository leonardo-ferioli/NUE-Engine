// The functions of GLSL.std.450. Those that a processor does not have as one exact instruction may be one float away from the nearest: C libraries differ there.
#include "kit.hpp"

#include <limits>
#include <numbers>

using namespace kit;

#define NEARLY(function, wanted, ...) CHECK(kit::gives({OpExtInst, function}, wanted, {__VA_ARGS__}, 1))

static constexpr float kInf = std::numeric_limits<float>::infinity(), kNan = std::numeric_limits<float>::quiet_NaN(), kPi = std::numbers::pi_v<float>;
static constexpr int32_t kLowest = std::numeric_limits<int32_t>::min();

TEST_CASE(rounding) {
    GLSL(GRound, F(0, 2, 2, -2), F(0.5, 1.5, 2.5, -1.5));                  // SPIR-V leaves halves open: the even one, as RoundEven
    GLSL(GRoundEven, F(0, 2, 2, -2), F(0.5, 1.5, 2.5, -1.5));
    GLSL(GTrunc, F(1, -1), F(1.9f, -1.9f));
    GLSL(GFloor, F(1, -2), F(1.5, -1.5));
    GLSL(GCeil, F(2, -1), F(1.5, -1.5));
    GLSL(GFract, F(0.5, 0.5, 0), F(1.5, -1.5, 3));
}

TEST_CASE(signs_and_limits) {
    GLSL(GFAbs, F(1.5, 0, 2), F(-1.5, -0.0f, 2));
    GLSL(GSAbs, I(5, 5, kLowest), I(-5, 5, kLowest));
    GLSL(GFSign, F(1, -1, 0), F(0.3f, -7, 0));
    GLSL(GSSign, I(1, -1, 0), I(9, -9, 0));
    GLSL(GFMin, F(1, 2, -3), F(1, 5, -3), F(4, 2, 0));
    GLSL(GFMax, F(4, 5, 0), F(1, 5, -3), F(4, 2, 0));
    GLSL(GNMin, F(1, 1, 2), F(kNan, 1, 3), F(1, kNan, 2));
    GLSL(GNMax, F(1, 1, 3), F(kNan, 1, 3), F(1, kNan, 2));
    GLSL(GUMin, U(1, 0), U(1, 7), U(0xffffffffu, 0));
    GLSL(GUMax, U(0xffffffffu, 7), U(1, 7), U(0xffffffffu, 0));
    GLSL(GSMin, I(-1, 0), I(1, 7), I(-1, 0));
    GLSL(GSMax, I(1, 7), I(1, 7), I(-1, 0));
    GLSL(GFClamp, F(0, 1, 0.5), F(-1, 2, 0.5), F(0, 0, 0), F(1, 1, 1));
    GLSL(GNClamp, F(0), F(kNan), F(0), F(1));
    GLSL(GUClamp, U(2, 5, 3), U(0, 9, 3), U(2, 2, 2), U(5, 5, 5));
    GLSL(GSClamp, I(-1, 1, 0), I(-9, 9, 0), I(-1, -1, -1), I(1, 1, 1));
}

TEST_CASE(mixtures) {
    GLSL(GFMix, F(15, 10, 20), F(10, 10, 10), F(20, 20, 20), F(0.5, 0, 1));
    GLSL(GStep, F(0, 1, 1), F(1, 1, 1), F(0.5, 1, 2));
    GLSL(GSmoothStep, F(0, 0.5, 1, 0.15625), F(0, 0, 0, 0), F(2, 2, 2, 4), F(-1, 1, 3, 1));
    GLSL(GFma, F(7), F(2), F(3), F(1));
    GLSL(GLdexp, F(12, 0.75), F(3, 3), I(2, -2));
}

TEST_CASE(curves) {
    NEARLY(GRadians, F(kPi, 0), F(180, 0));
    NEARLY(GDegrees, F(180), F(kPi));
    NEARLY(GSin, F(0, 1), F(0, kPi / 2));
    NEARLY(GCos, F(1, -1), F(0, kPi));
    NEARLY(GTan, F(0, 1), F(0, kPi / 4));
    NEARLY(GAsin, F(kPi / 2, 0), F(1, 0));
    NEARLY(GAcos, F(0, kPi), F(1, -1));
    NEARLY(GAtan, F(kPi / 4, -kPi / 4), F(1, -1));
    NEARLY(GAtan2, F(kPi / 4, 3 * kPi / 4, -kPi / 2, kPi), F(1, 1, -1, 0), F(1, -1, 0, -1));
    NEARLY(GSinh, F(1.17520119f), F(1));
    NEARLY(GCosh, F(1.54308063f), F(1));
    NEARLY(GTanh, F(0.761594156f), F(1));
    NEARLY(GAsinh, F(0.881373587f), F(1));
    NEARLY(GAcosh, F(0, 1.31695790f), F(1, 2));
    NEARLY(GAtanh, F(0.549306144f), F(0.5));
    NEARLY(GPow, F(8, 2, 1), F(2, 4, 5), F(3, 0.5, 0));
    NEARLY(GExp, F(1, 2.71828183f), F(0, 1));
    NEARLY(GLog, F(0, 0.693147181f), F(1, 2));
    NEARLY(GExp2, F(8, 0.5), F(3, -1));
    NEARLY(GLog2, F(3, -1), F(8, 0.5));
    NEARLY(GSqrt, F(3, 1.41421356f), F(9, 2));
    NEARLY(GInverseSqrt, F(0.5, 4), F(4, 0.0625));
}

TEST_CASE(geometry) {
    GLSL(GLength, F(5), F(3, 4));
    GLSL(GLength, F(2), F(-2));
    GLSL(GDistance, F(5), F(1, 1), F(4, 5));
    GLSL(GCross, F(0, 0, 1), F(1, 0, 0), F(0, 1, 0));
    GLSL(GCross, F(-3, 6, -3), F(1, 2, 3), F(4, 5, 6));
    GLSL(GNormalize, F(0.6f, 0.8f), F(3, 4));
    GLSL(GFaceForward, F(0, 1), F(0, 1), F(0, -1), F(0, 1));
    GLSL(GFaceForward, F(-0.0f, -1), F(0, 1), F(0, 1), F(0, 1));
    GLSL(GReflect, F(1, 1), F(1, -1), F(0, 1));
    GLSL(GRefract, F(0, -1), F(0, -1), F(0, 1), F(0.5));
    GLSL(GRefract, F(0, 0), F(1, 0), F(0, 1), F(2));                       // total reflection
}

TEST_CASE(places_of_bits) {
    GLSL(GFindILsb, I(3, -1, 31), U(8, 0, 0x80000000u));
    GLSL(GFindUMsb, I(3, -1, 31), U(15, 0, 0xffffffffu));
    GLSL(GFindSMsb, I(3, -1, -1, 30), I(15, 0, -1, kLowest));
}

TEST_CASE(packing) {
    GLSL(GPackUnorm4x8, U(0xff008040u), F(0.25, 0.5, -1, 2));              // 63.75 and 127.5; what lies outside goes to the end of the range
    GLSL(GPackSnorm4x8, U(0x4000817fu), F(1, -1, 0, 0.5));
    GLSL(GPackSnorm2x16, U(0x80017fffu), F(1, -1));
    GLSL(GPackUnorm2x16, U(0x8000ffffu), F(1, 0.5));
    GLSL(GPackHalf2x16, U(0xc0003c00u), F(1, -2));
    GLSL(GPackHalf2x16, U(0x7c000001u), F(5.9604644775390625e-8f, kInf));
    GLSL(GUnpackUnorm4x8, F(0, 1, 0.2f, 0.6f), U(0x9933ff00u));
    GLSL(GUnpackSnorm4x8, F(0, 1, -1, -1), U(0x80817f00u));
    GLSL(GUnpackSnorm2x16, F(1, -1), U(0x80007fffu));
    GLSL(GUnpackUnorm2x16, F(0, 1), U(0xffff0000u));
    GLSL(GUnpackHalf2x16, F(5.9604644775390625e-8f, kInf), U(0x7c000001u));
    GLSL(GUnpackHalf2x16, F(65504, -0.5), U(0xb8007bffu));
}

// Two results: a struct of both, or the second one written where a pointer says.
TEST_CASE(numbers_in_two_parts) {
    const auto both = [](uint32_t structured, uint32_t pointed, const Value& in, const Value& first, const Value& second) {
        Shader s;
        const Id a = s.type_of(first), b = s.type_of(second), all = s.type(OpTypeStruct, {a, b}), v = s.make(in);
        const Id r = s.ext(structured, all, {v});
        s.give(0, s.op_id(OpCompositeExtract, a, {r, 0}), first);
        s.give(1, s.op_id(OpCompositeExtract, b, {r, 1}), second);
        const Id place = s.local(b);
        s.give(2, s.ext(pointed, a, {v, place}), first);
        s.give(3, s.load(b, place), second);
        Invocation io;
        return run(s.done(), io) && same(first, io.outputs[0], "the first part") && same(second, io.outputs[1], "the second part")
            && same(first, io.outputs[2], "the first part, with a pointer") && same(second, io.outputs[3], "the second part, with a pointer");
    };
    CHECK(both(GModfStruct, GModf, F(2.75, -2.75, 3), F(0.75, -0.75, 0), F(2, -2, 3)));
    CHECK(both(GModfStruct, GModf, F(-kInf), F(-0.0f), F(-kInf)));
    CHECK(both(GFrexpStruct, GFrexp, F(8, -0.75, 0), F(0.5, -0.75, 0), I(4, 0, 0)));
}

TEST_MAIN_BEGIN
RUN(rounding);
RUN(signs_and_limits);
RUN(mixtures);
RUN(curves);
RUN(geometry);
RUN(places_of_bits);
RUN(packing);
RUN(numbers_in_two_parts);
TEST_MAIN_END
