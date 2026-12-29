// Operations of three operands: products with a sum, choices, the power of LIT.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

Translator::Result Translator::three(const Alu& i) {
    // The variants of a product double, quadruple or halve all of the result.
    const auto scaled = [&](Id v, uint32_t variant) {
        return Result{variant ? c_.op_f(OpFMul, v, c_.f(variant == 1 ? 2.0f : variant == 2 ? 4.0f : 0.5f)) : v, true};
    };
    const auto choice = [&](Id first) {                    // the chosen operand keeps its 32 bits, unless it is clamped
        const Id v = c_.select_u(first, operand_u(i, 1), operand_u(i, 2));
        return i.clamp ? Result{c_.as_f(v), true} : Result{v, false};
    };
    switch (i.op) {
        case op3::MULADD: case op3::MULADD_M2: case op3::MULADD_M4: case op3::MULADD_D2:
            return scaled(c_.op_f(OpFAdd, product(i, 0, 1), operand_f(i, 2)), i.op - op3::MULADD);
        case op3::MULADD_IEEE: case op3::MULADD_IEEE_M2: case op3::MULADD_IEEE_M4: case op3::MULADD_IEEE_D2:
            return scaled(c_.op_f(OpFAdd, c_.op_f(OpFMul, operand_f(i, 0), operand_f(i, 1)), operand_f(i, 2)), i.op - op3::MULADD_IEEE);
        // y^w of LIT is 2^(w log2 y): this is its product. A logarithm of 0 came as the lowest number, and has to stay it.
        case op3::MUL_LIT: case op3::MUL_LIT_M2: case op3::MUL_LIT_M4: case op3::MUL_LIT_D2: {
            const Id a = operand_f(i, 0), b = operand_f(i, 1), c = operand_f(i, 2), lowest = c_.as_f(c_.u(0xFF7FFFFF));
            const Id power = c_.op_b(OpFOrdGreaterThan, b, lowest), lit = c_.op_b(OpFOrdGreaterThan, c, c_.f(0));       // neither holds for NaN
            return scaled(c_.select_f(c_.and_b(power, lit), product(a, b, plain_number(i, 0)), lowest), i.op - op3::MUL_LIT);
        }
        case op3::CNDE: return choice(c_.op_b(OpFOrdEqual, operand_f(i, 0), c_.f(0)));
        case op3::CNDGT: return choice(c_.op_b(OpFOrdGreaterThan, operand_f(i, 0), c_.f(0)));
        case op3::CNDGE: return choice(c_.op_b(OpFOrdGreaterThanEqual, operand_f(i, 0), c_.f(0)));
        case op3::CNDE_INT: return choice(c_.op_b(OpIEqual, operand_i(i, 0), c_.i(0)));
        case op3::CNDGT_INT: return choice(c_.op_b(OpSGreaterThan, operand_i(i, 0), c_.i(0)));
        case op3::CNDGE_INT: return choice(c_.op_b(OpSGreaterThanEqual, operand_i(i, 0), c_.i(0)));
        case op3::MULADD_64: case op3::MULADD_64_M2: case op3::MULADD_64_M4: case op3::MULADD_64_D2: stop("%s: numbers of 64 bits are not translated", i.info->name);
        default: stop("%s is not translated", i.info->name);
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
