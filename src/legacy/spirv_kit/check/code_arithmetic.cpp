// Numbers: arithmetic, comparisons, bits, matrices.
#include "check/code.hpp"

namespace nue::legacy::spirv::detail {

bool CodeCheck::arithmetic() {
    const Instruction& in = *in_;
    const auto floats = [&] {
        result(Kind::Float);
        for (uint32_t n = 1; n <= in.args.size(); ++n) exactly(n, in.type);
        return true;
    };
    const auto integers = [&] {
        const uint32_t count = result(Kind::Int).count;
        for (uint32_t n = 1; n <= in.args.size(); ++n) numeric(n, Kind::Int, count);
        return true;
    };
    switch (in.op) {
        case OpFNegate: case OpFAdd: case OpFSub: case OpFMul: case OpFDiv: case OpFRem: case OpFMod: case OpQuantizeToF16: return floats();
        case OpDPdx: case OpDPdy: case OpFwidth: case OpDPdxFine: case OpDPdyFine: case OpFwidthFine: case OpDPdxCoarse: case OpDPdyCoarse: case OpFwidthCoarse:
            if (p_.model != kFragment) wrong("only in a fragment shader");
            return floats();
        case OpSNegate: case OpIAdd: case OpISub: case OpIMul: case OpSDiv: case OpSRem: case OpSMod: case OpNot: case OpBitwiseOr: case OpBitwiseXor: case OpBitwiseAnd:
            return integers();
        case OpUDiv: case OpUMod:
            if (result(Kind::Int).is_signed) wrong("its result is a " + p_.describe(in.type) + ", not without a sign");
            exactly(1, in.type); exactly(2, in.type);
            return true;
        case OpVectorTimesScalar:
            if (result(Kind::Float).count == 1) wrong("its result is a float");
            exactly(1, in.type); numeric(2, Kind::Float, 1);
            return true;
        case OpDot: {
            if (result(Kind::Float).count != 1) wrong("its result is a " + p_.describe(in.type));
            const Numbers x = numbers_of(1);
            if (x.kind != Kind::Float || x.count == 1) wrong_operand(1, "a vector of floats");
            exactly(2, type_id(1));
            return true;
        }
        case OpConvertFToU:
            if (result(Kind::Int).is_signed) wrong("its result is a " + p_.describe(in.type) + ", not without a sign");
            numeric(1, Kind::Float, result(Kind::Int).count);
            return true;
        case OpConvertFToS: numeric(1, Kind::Float, result(Kind::Int).count); return true;
        case OpConvertSToF: case OpConvertUToF: numeric(1, Kind::Int, result(Kind::Float).count); return true;
        case OpBitcast: {
            const Numbers r = numbers(p_, in.type), x = numbers_of(1);
            if (r.kind != Kind::Int && r.kind != Kind::Float) wrong("its result is a " + p_.describe(in.type));
            if ((x.kind != Kind::Int && x.kind != Kind::Float) || x.count != r.count) wrong_operand(1, "as many bits as a " + p_.describe(in.type));
            return true;
        }
        case OpIAddCarry: case OpISubBorrow: case OpUMulExtended: wide(false); return true;
        case OpSMulExtended: wide(true); return true;
        default: return false;
    }
}

// A struct of two: the low word and the carry or the high word.
void CodeCheck::wide(bool is_signed) {
    const Type& t = p_.type(in_->type);
    if (t.kind != Kind::Struct || t.members.size() != 2 || t.members[0] != t.members[1]) wrong("its result is a " + p_.describe(in_->type) + ", not a struct of two equal members");
    const Numbers part = numbers(p_, t.members[0]);
    if (part.kind != Kind::Int || (part.is_signed && !is_signed)) wrong("the members of its result are each a " + p_.describe(t.members[0]));
    exactly(1, t.members[0]);
    exactly(2, t.members[0]);
}

bool CodeCheck::comparison() {
    const Instruction& in = *in_;
    switch (in.op) {
        case OpIEqual: case OpINotEqual: case OpUGreaterThan: case OpSGreaterThan: case OpUGreaterThanEqual: case OpSGreaterThanEqual: case OpULessThan: case OpSLessThan:
        case OpULessThanEqual: case OpSLessThanEqual: {
            const uint32_t count = result(Kind::Bool).count;
            numeric(1, Kind::Int, count); numeric(2, Kind::Int, count);
            return true;
        }
        case OpFOrdEqual: case OpFUnordEqual: case OpFOrdNotEqual: case OpFUnordNotEqual: case OpFOrdLessThan: case OpFUnordLessThan: case OpFOrdGreaterThan:
        case OpFUnordGreaterThan: case OpFOrdLessThanEqual: case OpFUnordLessThanEqual: case OpFOrdGreaterThanEqual: case OpFUnordGreaterThanEqual: {
            const uint32_t count = result(Kind::Bool).count;
            numeric(1, Kind::Float, count); numeric(2, Kind::Float, count);
            return true;
        }
        case OpIsNan: case OpIsInf: numeric(1, Kind::Float, result(Kind::Bool).count); return true;
        case OpLogicalEqual: case OpLogicalNotEqual: case OpLogicalOr: case OpLogicalAnd: case OpLogicalNot:
            result(Kind::Bool);
            for (uint32_t n = 1; n <= in.args.size(); ++n) exactly(n, in.type);
            return true;
        case OpAny: case OpAll: {
            if (result(Kind::Bool).count != 1) wrong("its result is a " + p_.describe(in.type));
            const Numbers x = numbers_of(1);
            if (x.kind != Kind::Bool || x.count == 1) wrong_operand(1, "a vector of bools");
            return true;
        }
        case OpSelect: {
            const Numbers r = numbers(p_, in.type), condition = numbers_of(1);
            const bool since_1_4 = p_.version >= 0x10400;
            if (r.kind == Kind::Void && (!since_1_4 || p_.type(in.type).kind == Kind::Pointer || p_.type(in.type).opaque)) wrong("its result is a " + p_.describe(in.type));
            if (condition.kind != Kind::Bool) wrong_operand(1, "a bool or a vector of them");
            // Before SPIR-V 1.4 one bool chooses between scalars only; a vector takes a bool for each component.
            if (condition.count != 1 && condition.count != r.count) wrong_operand(1, std::to_string(r.count) + " bools");
            if (condition.count == 1 && r.count != 1 && !since_1_4) wrong_operand(1, "a bool for each of the " + std::to_string(r.count) + " components, which this version asks for");
            exactly(2, in.type); exactly(3, in.type);
            return true;
        }
        default: return false;
    }
}

bool CodeCheck::bits() {
    const Instruction& in = *in_;
    switch (in.op) {
        case OpShiftRightLogical: case OpShiftRightArithmetic: case OpShiftLeftLogical: {
            const uint32_t count = result(Kind::Int).count;
            numeric(1, Kind::Int, count); numeric(2, Kind::Int, count);
            return true;
        }
        case OpBitFieldInsert:
            result(Kind::Int);
            exactly(1, in.type); exactly(2, in.type); numeric(3, Kind::Int, 1); numeric(4, Kind::Int, 1);
            return true;
        case OpBitFieldSExtract: case OpBitFieldUExtract:
            result(Kind::Int);
            exactly(1, in.type); numeric(2, Kind::Int, 1); numeric(3, Kind::Int, 1);
            return true;
        case OpBitReverse: result(Kind::Int); exactly(1, in.type); return true;
        case OpBitCount: numeric(1, Kind::Int, result(Kind::Int).count); return true;
        default: return false;
    }
}

bool CodeCheck::matrix() {
    const Instruction& in = *in_;
    const Type& r = p_.type(in.type);
    const auto columns = [&](uint32_t n) -> const Type& {
        if (type(n).kind != Kind::Matrix) wrong_operand(n, "a matrix");
        return type(n);
    };
    const auto rows = [&](const Type& t) { return p_.type(t.element).count; };
    const auto returns = [&](bool fits) { if (!fits) wrong("its result is a " + p_.describe(in.type) + ", which its operands do not make"); };
    switch (in.op) {
        case OpTranspose: {
            const Type& m = columns(1);
            returns(r.kind == Kind::Matrix && r.count == rows(m) && rows(r) == m.count);
            return true;
        }
        case OpMatrixTimesScalar: returns(r.kind == Kind::Matrix); exactly(1, in.type); numeric(2, Kind::Float, 1); return true;
        case OpVectorTimesMatrix: {
            const Type& m = columns(2);
            numeric(1, Kind::Float, rows(m));
            returns(result(Kind::Float).count == m.count);
            return true;
        }
        case OpMatrixTimesVector: {
            const Type& m = columns(1);
            numeric(2, Kind::Float, m.count);
            returns(in.type == m.element);
            return true;
        }
        case OpMatrixTimesMatrix: {
            const Type &a = columns(1), &b = columns(2);
            if (a.count != rows(b)) wrong_operand(2, "a matrix of " + std::to_string(a.count) + " rows");
            returns(r.kind == Kind::Matrix && r.element == a.element && r.count == b.count);
            return true;
        }
        case OpOuterProduct: {
            returns(r.kind == Kind::Matrix);
            exactly(1, r.element);
            numeric(2, Kind::Float, r.count);
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
