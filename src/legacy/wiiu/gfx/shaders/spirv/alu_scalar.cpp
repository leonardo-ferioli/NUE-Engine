// What only the fifth unit knows: reciprocals, roots, powers and logarithms of 2, sine and cosine, conversions, products of integers.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

static constexpr uint32_t kLargestFloat = 0x7F7FFFFF;

// Infinity by its bits, so that a compiler that takes for granted that there is none does not remove the question.
Id Translator::finite(Id number, uint32_t largest) {
    const Id bits = c_.f_bits(number), infinite = c_.op_b(OpIEqual, c_.op_u(OpBitwiseAnd, bits, c_.u(0x7FFFFFFF)), c_.u(0x7F800000));
    const Id limit = c_.op_u(OpBitwiseOr, c_.op_u(OpBitwiseAnd, bits, c_.u(0x80000000)), c_.u(largest));
    return c_.as_f(c_.select_u(infinite, limit, bits));
}

std::optional<Translator::Result> Translator::scalar(const Alu& i) {
    if (i.op < op2::MOVA_GPR_INT) return std::nullopt;
    const auto number = [](Id v) { return Result{v, true}; };
    const auto whole = [](Id v) { return Result{v, false}; };
    const auto reciprocal = [&] { return c_.op_f(OpFDiv, c_.f(1), operand_f(i, 0)); };
    const auto root = [&] { return c_.glsl_f(GInverseSqrt, {operand_f(i, 0)}); };
    // The upper half of a product of 64 bits.
    const auto high = [&](uint32_t op, Id type, Id a, Id b) {
        const Id pair = c_.m.pure(op, c_.m.type(OpTypeStruct, {type, type}), {a, b});
        return c_.m.pure(OpCompositeExtract, type, {pair, 1});
    };
    // An angle in turns. Whole turns go first: what is left is exact, and small enough for a graphics card's sine.
    const auto angle = [&] {
        const Id turns = operand_f(i, 0), part = c_.op_f(OpFSub, turns, c_.glsl_f(GRoundEven, {turns}));
        return c_.op_f(OpFMul, part, c_.f(6.283185307179586f));
    };
    switch (i.op) {
        case op2::EXP_IEEE: return number(c_.glsl_f(GExp2, {operand_f(i, 0)}));
        case op2::LOG_IEEE: return number(c_.glsl_f(GLog2, {operand_f(i, 0)}));
        case op2::LOG_CLAMPED: {
            const Id v = c_.glsl_f(GLog2, {operand_f(i, 0)}), lowest = c_.u(0xFF800000);
            return number(c_.as_f(c_.select_u(c_.op_b(OpIEqual, c_.f_bits(v), lowest), c_.u(0x80000000 | kLargestFloat), c_.f_bits(v))));
        }
        case op2::RECIP_IEEE: return number(reciprocal());
        case op2::RECIP_CLAMPED: return number(finite(reciprocal(), kLargestFloat));
        case op2::RECIP_FF: return number(finite(reciprocal(), 0));
        case op2::RECIPSQRT_IEEE: return number(root());
        case op2::RECIPSQRT_CLAMPED: return number(finite(root(), kLargestFloat));
        case op2::RECIPSQRT_FF: return number(finite(root(), 0));
        case op2::SQRT_IEEE: return number(c_.glsl_f(GSqrt, {operand_f(i, 0)}));
        case op2::SIN: return number(c_.glsl_f(GSin, {angle()}));
        case op2::COS: return number(c_.glsl_f(GCos, {angle()}));
        case op2::INT_TO_FLT: return number(c_.op_f(OpConvertSToF, operand_i(i, 0)));
        case op2::UINT_TO_FLT: return number(c_.op_f(OpConvertUToF, operand_u(i, 0)));
        // Towards 0. What does not fit becomes the nearest number that does, NaN becomes 0; SPIR-V leaves both open, so that they never reach the conversion.
        case op2::FLT_TO_INT: {
            const Id v = c_.glsl_f(GTrunc, {operand_f(i, 0)}), top = c_.f(2147483648.0f), bottom = c_.f(-2147483648.0f);
            const Id above = c_.op_b(OpFOrdGreaterThanEqual, v, top), below = c_.op_b(OpFOrdLessThan, v, bottom);
            const Id fits = c_.and_b(c_.op_b(OpFOrdGreaterThanEqual, v, bottom), c_.op_b(OpFOrdLessThan, v, top));
            const Id made = c_.i_bits(c_.op_i(OpConvertFToS, c_.select_f(fits, v, c_.f(0))));
            return whole(c_.select_u(above, c_.u(0x7FFFFFFF), c_.select_u(below, c_.u(0x80000000), made)));
        }
        case op2::FLT_TO_UINT: {
            const Id v = c_.glsl_f(GTrunc, {operand_f(i, 0)}), top = c_.f(4294967296.0f);
            const Id fits = c_.and_b(c_.op_b(OpFOrdGreaterThanEqual, v, c_.f(0)), c_.op_b(OpFOrdLessThan, v, top));
            const Id made = c_.op_u(OpConvertFToU, c_.select_f(fits, v, c_.f(0)));
            return whole(c_.select_u(c_.op_b(OpFOrdGreaterThanEqual, v, top), c_.u(0xFFFFFFFF), made));
        }
        case op2::MULLO_INT: case op2::MULLO_UINT: return whole(c_.op_u(OpIMul, operand_u(i, 0), operand_u(i, 1)));
        case op2::MULHI_INT: return whole(c_.i_bits(high(OpSMulExtended, c_.t_i, operand_i(i, 0), operand_i(i, 1))));
        case op2::MULHI_UINT: return whole(high(OpUMulExtended, c_.t_u, operand_u(i, 0), operand_u(i, 1)));
        // 2^32 / x. The console's is an approximation that a division corrects afterwards; this one is exact, less 1 where x is a power of 2.
        case op2::RECIP_UINT: return whole(c_.op_u(OpUDiv, c_.u(0xFFFFFFFF), c_.glsl_u(GUMax, {operand_u(i, 0), c_.u(1)})));
        case op2::RECIP_INT: stop("RECIP_INT: what the console gives is not known");
        default: return std::nullopt;
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
