// Operations of one and two operands that every unit knows.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

// AR takes whole numbers from -256 to 255. Anything else gives -256, whichever side it is on.
Translator::Result Translator::move_address(const Alu& i) {
    Id v;
    if (i.op == op2::MOVA_INT) {
        v = operand_i(i, 0);
        const Id outside = c_.or_b(c_.op_b(OpSLessThan, v, c_.i(-256)), c_.op_b(OpSGreaterThan, v, c_.i(255)));
        v = c_.select(c_.t_i, outside, c_.i(-256), v);
    } else {
        Id f = operand_f(i, 0);
        if (i.op == op2::MOVA) f = c_.op_f(OpFAdd, f, c_.f(0.5f));
        f = c_.glsl_f(GFloor, {f});
        const Id inside = c_.and_b(c_.op_b(OpFOrdGreaterThanEqual, f, c_.f(-256)), c_.op_b(OpFOrdLessThanEqual, f, c_.f(255)));      // not for NaN
        v = c_.op_i(OpConvertFToS, c_.select_f(inside, f, c_.f(-256)));
    }
    const Id bits = c_.i_bits(v);
    const Id when = applies(i);
    next_address_.emplace_back(i.channel, when ? c_.select_u(when, bits, c_.load(address_[i.channel])) : bits);
    return {bits, false};
}

Translator::Result Translator::two(const Alu& i) {
    if (const auto r = test(i)) return *r;
    if (const auto r = scalar(i)) return *r;
    const auto a = [&] { return operand_f(i, 0); };
    const auto b = [&] { return operand_f(i, 1); };
    const auto number = [](Id v) { return Result{v, true}; };
    const auto whole = [](Id v) { return Result{v, false}; };
    const auto integers = [&](uint32_t op) { return whole(c_.op_u(op, operand_u(i, 0), operand_u(i, 1))); };
    // A shift by more than 31 leaves nothing: 0, or the sign.
    const auto shift = [&](uint32_t op) {
        const Id n = operand_u(i, 1), inside = c_.op_b(OpULessThan, n, c_.u(32)), low = c_.op_u(OpBitwiseAnd, n, c_.u(31));
        return whole(c_.select_u(inside, c_.op_u(op, operand_u(i, 0), low), c_.u(0)));
    };
    switch (i.op) {
        case op2::ADD: return number(c_.op_f(OpFAdd, a(), b()));
        case op2::MUL: return number(product(i, 0, 1));
        case op2::MUL_IEEE: return number(c_.op_f(OpFMul, a(), b()));
        case op2::MAX: { const Id x = a(), y = b(); return number(c_.select_f(c_.op_b(OpFOrdGreaterThanEqual, x, y), x, y)); }
        case op2::MIN: { const Id x = a(), y = b(); return number(c_.select_f(c_.op_b(OpFOrdLessThan, x, y), x, y)); }
        case op2::MAX_DX10: return number(c_.glsl_f(GNMax, {a(), b()}));           // the number, when the other is NaN
        case op2::MIN_DX10: return number(c_.glsl_f(GNMin, {a(), b()}));
        case op2::FRACT: { const Id x = a(); return number(c_.op_f(OpFSub, x, c_.glsl_f(GFloor, {x}))); }
        case op2::TRUNC: return number(c_.glsl_f(GTrunc, {a()}));
        case op2::CEIL: return number(c_.glsl_f(GCeil, {a()}));
        case op2::RNDNE: return number(c_.glsl_f(GRoundEven, {a()}));
        case op2::FLOOR: return number(c_.glsl_f(GFloor, {a()}));
        case op2::MOVA: case op2::MOVA_FLOOR: case op2::MOVA_INT: return move_address(i);
        case op2::MOV: return i.output || i.clamp ? number(a()) : whole(operand_u(i, 0));      // without modifiers any 32 bits pass
        case op2::AND_INT: return integers(OpBitwiseAnd);
        case op2::OR_INT: return integers(OpBitwiseOr);
        case op2::XOR_INT: return integers(OpBitwiseXor);
        case op2::NOT_INT: return whole(c_.op_u(OpNot, operand_u(i, 0)));
        case op2::ADD_INT: return integers(OpIAdd);
        case op2::SUB_INT: return integers(OpISub);
        case op2::MAX_INT: return whole(c_.i_bits(c_.glsl_i(GSMax, {operand_i(i, 0), operand_i(i, 1)})));
        case op2::MIN_INT: return whole(c_.i_bits(c_.glsl_i(GSMin, {operand_i(i, 0), operand_i(i, 1)})));
        case op2::MAX_UINT: return whole(c_.glsl_u(GUMax, {operand_u(i, 0), operand_u(i, 1)}));
        case op2::MIN_UINT: return whole(c_.glsl_u(GUMin, {operand_u(i, 0), operand_u(i, 1)}));
        case op2::LSHL_INT: return shift(OpShiftLeftLogical);
        case op2::LSHR_INT: return shift(OpShiftRightLogical);
        case op2::ASHR_INT: return whole(c_.i_bits(c_.op_i(OpShiftRightArithmetic, operand_i(i, 0), c_.glsl_u(GUMin, {operand_u(i, 1), c_.u(31)}))));
        case op2::MOVA_GPR_INT: stop("MOVA_GPR_INT, which this processor does not have");
        default: break;
    }
    if (i.info->name && (i.op == op2::FREXP_64 || i.op == op2::ADD_64 || i.op == op2::MUL_64 || i.op == op2::FLT64_TO_FLT32 || i.op == op2::FLT32_TO_FLT64 || i.op == op2::LDEXP_64 ||
                         i.op == op2::FRACT_64))
        stop("%s: numbers of 64 bits are not translated", i.info->name);
    stop("%s is not translated", i.info->name);
}

}  // namespace nue::legacy::wiiu::latte::translation
