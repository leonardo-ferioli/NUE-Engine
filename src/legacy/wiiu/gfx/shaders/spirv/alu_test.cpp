// Comparisons: SETxx gives a value, KILLxx throws the pixel away, PRED_SETxx says which instructions and which pixels go on.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

namespace {
enum class Way : uint8_t { Value, ValueInt, Kill, Predicate, PredicatePush };
enum class Kind : uint8_t { Float, Int, Uint };
struct Test { Way way; Kind kind; char compare; };         // = equal, ! not equal, > greater, g greater or equal, < less, l less or equal
std::optional<Test> test_of(uint32_t op) {
    using W = Way;
    using K = Kind;
    switch (op) {
        case op2::SETE: return Test{W::Value, K::Float, '='};
        case op2::SETGT: return Test{W::Value, K::Float, '>'};
        case op2::SETGE: return Test{W::Value, K::Float, 'g'};
        case op2::SETNE: return Test{W::Value, K::Float, '!'};
        case op2::SETE_DX10: return Test{W::ValueInt, K::Float, '='};
        case op2::SETGT_DX10: return Test{W::ValueInt, K::Float, '>'};
        case op2::SETGE_DX10: return Test{W::ValueInt, K::Float, 'g'};
        case op2::SETNE_DX10: return Test{W::ValueInt, K::Float, '!'};
        case op2::SETE_INT: return Test{W::ValueInt, K::Int, '='};
        case op2::SETGT_INT: return Test{W::ValueInt, K::Int, '>'};
        case op2::SETGE_INT: return Test{W::ValueInt, K::Int, 'g'};
        case op2::SETNE_INT: return Test{W::ValueInt, K::Int, '!'};
        case op2::SETGT_UINT: return Test{W::ValueInt, K::Uint, '>'};
        case op2::SETGE_UINT: return Test{W::ValueInt, K::Uint, 'g'};
        case op2::KILLE: return Test{W::Kill, K::Float, '='};
        case op2::KILLGT: return Test{W::Kill, K::Float, '>'};
        case op2::KILLGE: return Test{W::Kill, K::Float, 'g'};
        case op2::KILLNE: return Test{W::Kill, K::Float, '!'};
        case op2::KILLGT_UINT: return Test{W::Kill, K::Uint, '>'};
        case op2::KILLGE_UINT: return Test{W::Kill, K::Uint, 'g'};
        case op2::KILLE_INT: return Test{W::Kill, K::Int, '='};
        case op2::KILLGT_INT: return Test{W::Kill, K::Int, '>'};
        case op2::KILLGE_INT: return Test{W::Kill, K::Int, 'g'};
        case op2::KILLNE_INT: return Test{W::Kill, K::Int, '!'};
        case op2::PRED_SETE: return Test{W::Predicate, K::Float, '='};
        case op2::PRED_SETGT: return Test{W::Predicate, K::Float, '>'};
        case op2::PRED_SETGE: return Test{W::Predicate, K::Float, 'g'};
        case op2::PRED_SETNE: return Test{W::Predicate, K::Float, '!'};
        case op2::PRED_SETGT_UINT: return Test{W::Predicate, K::Uint, '>'};
        case op2::PRED_SETGE_UINT: return Test{W::Predicate, K::Uint, 'g'};
        case op2::PRED_SETE_INT: return Test{W::Predicate, K::Int, '='};
        case op2::PRED_SETGT_INT: return Test{W::Predicate, K::Int, '>'};
        case op2::PRED_SETGE_INT: return Test{W::Predicate, K::Int, 'g'};
        case op2::PRED_SETNE_INT: return Test{W::Predicate, K::Int, '!'};
        case op2::PRED_SETE_PUSH: return Test{W::PredicatePush, K::Float, '='};
        case op2::PRED_SETGT_PUSH: return Test{W::PredicatePush, K::Float, '>'};
        case op2::PRED_SETGE_PUSH: return Test{W::PredicatePush, K::Float, 'g'};
        case op2::PRED_SETNE_PUSH: return Test{W::PredicatePush, K::Float, '!'};
        case op2::PRED_SETE_PUSH_INT: return Test{W::PredicatePush, K::Int, '='};
        case op2::PRED_SETGT_PUSH_INT: return Test{W::PredicatePush, K::Int, '>'};
        case op2::PRED_SETGE_PUSH_INT: return Test{W::PredicatePush, K::Int, 'g'};
        case op2::PRED_SETNE_PUSH_INT: return Test{W::PredicatePush, K::Int, '!'};
        case op2::PRED_SETLT_PUSH_INT: return Test{W::PredicatePush, K::Int, '<'};
        case op2::PRED_SETLE_PUSH_INT: return Test{W::PredicatePush, K::Int, 'l'};
        default: return std::nullopt;
    }
}
uint32_t compare_op(Kind kind, char compare) {
    const auto pick = [kind](uint32_t f, uint32_t i, uint32_t u) { return kind == Kind::Float ? f : kind == Kind::Int ? i : u; };
    switch (compare) {
        case '=': return pick(OpFOrdEqual, OpIEqual, OpIEqual);
        case '!': return pick(OpFUnordNotEqual, OpINotEqual, OpINotEqual);     // NaN is not equal to anything
        case '>': return pick(OpFOrdGreaterThan, OpSGreaterThan, OpUGreaterThan);
        case 'g': return pick(OpFOrdGreaterThanEqual, OpSGreaterThanEqual, OpUGreaterThanEqual);
        case '<': return pick(OpFOrdLessThan, OpSLessThan, OpULessThan);
        default: return pick(OpFOrdLessThanEqual, OpSLessThanEqual, OpULessThanEqual);
    }
}
}  // namespace

std::optional<Translator::Result> Translator::test(const Alu& i) {
    const Id zero = c_.f(0), one = c_.f(1);
    // What a test of the predicate does with its answer. The value that it leaves is a counter of how deep the pixel is switched off: 0 for one that goes on.
    const auto decide = [&](Id passes, Id value) {
        const Id when = applies(i);                                // who does not carry the instruction out keeps the predicate, and goes on
        if (i.update_execute) {
            const Id on = when ? c_.or_b(c_.not_b(when), passes) : passes;
            pending_ = pending_ ? c_.and_b(pending_, on) : on;
        }
        if (i.update_predicate) next_predicate_ = when ? c_.select_b(when, passes, predicate_ ? predicate_ : c_.truth(true)) : passes;
        return Result{value, true};
    };
    const auto simple = [&](Id passes) { return decide(passes, c_.select_f(passes, zero, one)); };
    switch (i.op) {
        case op2::PRED_SET_INV: {                                  // 1 becomes 0 and goes on, 0 becomes 1, a deeper one stays as it is
            const Id a = operand_f(i, 0), was_one = c_.op_b(OpFOrdEqual, a, one);
            return decide(was_one, c_.select_f(was_one, zero, c_.select_f(c_.op_b(OpFOrdEqual, a, zero), one, a)));
        }
        case op2::PRED_SET_POP: {                                  // src1 levels up
            const Id a = operand_f(i, 0), b = operand_f(i, 1), up = c_.op_b(OpFOrdLessThanEqual, a, b);
            return decide(up, c_.select_f(up, zero, c_.op_f(OpFSub, a, b)));
        }
        case op2::PRED_SET_CLR: return decide(c_.truth(false), c_.as_f(c_.u(0x7F7FFFFF)));
        case op2::PRED_SET_RESTORE: {
            const Id a = operand_f(i, 0), on = c_.op_b(OpFOrdEqual, a, zero);
            return decide(on, c_.select_f(on, zero, a));
        }
        case op2::PRED_SETGT_64: case op2::PRED_SETE_64: case op2::PRED_SETGE_64: stop("%s: numbers of 64 bits are not translated", i.info->name);
        default: break;
    }
    const auto t = test_of(i.op);
    if (!t) return std::nullopt;
    const auto operand = [&](uint32_t n) { return t->kind == Kind::Float ? operand_f(i, n) : t->kind == Kind::Int ? operand_i(i, n) : operand_u(i, n); };
    const uint32_t op = compare_op(t->kind, t->compare);
    if (t->way == Way::PredicatePush) {                            // the test is against 0, and only for those who are on (src0 is their counter)
        const Id a = operand_f(i, 0), on = c_.op_b(OpFOrdEqual, a, zero);
        const Id passes = c_.and_b(on, c_.op_b(op, operand(1), t->kind == Kind::Float ? zero : c_.i(0)));
        return decide(passes, c_.select_f(passes, zero, c_.op_f(OpFAdd, a, one)));
    }
    const Id a = operand(0), b = operand(1), passes = c_.op_b(op, a, b);
    switch (t->way) {
        case Way::Value: return Result{c_.select_f(passes, one, zero), true};
        case Way::ValueInt: return Result{c_.select_u(passes, c_.u(0xFFFFFFFF), c_.u(0)), false};
        case Way::Kill: {
            const Id when = applies(i);
            if (is_pixel()) kill(when ? c_.and_b(when, passes) : passes);
            return Result{c_.select_f(passes, one, zero), true};
        }
        default: return simple(passes);
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
