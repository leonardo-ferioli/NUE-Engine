// Groups of arithmetic: every operand is read before any result is written, and the results are the PV and PS of the next group.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

void Translator::clause_begin(const AluClause& a) {
    if (a.other_constants) stop("a clause reads the constants of another stage (ALT_CONST)");
    clause_ = &a;
    pv_ = {}; ps_ = 0;                                     // they do not last from one clause to the next
    predicate_ = 0; pending_ = 0;
}

Id Translator::applies(const Alu& i) {
    if (i.predicate < 2) return 0;
    const Id p = predicate_ ? predicate_ : c_.truth(true);
    return i.predicate == 3 ? p : c_.not_b(p);
}

// A result with its modifiers, as bits. They are for floats; the console leaves what they do to integers open.
Id Translator::modified(const Alu& i, const Result& r) {
    if (!r.number) return r.value;
    Id v = r.value;
    if (i.output) v = c_.op_f(OpFMul, v, c_.f(i.output == 1 ? 2.0f : i.output == 2 ? 4.0f : 0.5f));
    if (i.clamp) v = c_.glsl_f(GNClamp, {v, c_.f(0), c_.f(1)});
    return c_.f_bits(v);
}

void Translator::group(const Group& g) {
    std::array<Id, 5> result{};
    next_address_.clear();
    next_predicate_ = 0;
    for (const Alu& i : g.instructions) {
        if (!i.three && i.op == op2::NOP) continue;
        const Result r = i.info->unit == Unit::Reduction && !i.three ? reduce(g, i.op, i.channel) : i.three ? three(i) : two(i);
        if (!r.value) continue;                            // nothing to write (a KILL outside of a pixel program)
        Id v = modified(i, r);
        if (const Id when = applies(i)) {                  // an instruction that is not carried out leaves PV and PS as they were, too
            const Id before = i.unit == 4 ? ps_ : pv_[i.unit];
            if (before) v = c_.select_u(when, v, before);
        }
        result[i.unit] = v;
    }
    // Temporaries and registers in the order of the units: when the scalar unit writes the same place as a vector unit, it wins.
    for (uint32_t unit = 0; unit < 5; ++unit) {
        for (const Alu& i : g.instructions) {
            if (i.unit != unit || !i.write || !result[unit]) continue;
            const Id offset = i.target_relative ? i.index == 4 ? loop_index() : i.index > 4 ? index_of(i) : c_.as_i(c_.load(address_[0])) : 0;
            Id v = result[unit];
            if (const Id when = applies(i)) v = c_.select_u(when, v, offset ? read_indexed(i.target, offset, i.channel) : read_register(i.target, i.channel));
            if (offset) write_indexed(i.target, offset, i.channel, v);
            else write_register(i.target, i.channel, v);
        }
    }
    for (uint32_t unit = 0; unit < 4; ++unit) pv_[unit] = result[unit];
    ps_ = result[4];
    for (const auto& [channel, v] : next_address_) c_.store(address_[channel], v);
    if (next_predicate_) predicate_ = next_predicate_;
}

// 0 times anything is 0, also infinity and NaN: what Direct3D 9 taught shaders to expect. `plain`: one side is known to be an ordinary number, so that multiplying does the same.
Id Translator::product(Id a, Id b, bool plain) {
    const Id p = c_.op_f(OpFMul, a, b);
    if (plain || a == b) return p;
    const Id zero = c_.f(0);
    return c_.select_f(c_.or_b(c_.op_b(OpFOrdEqual, a, zero), c_.op_b(OpFOrdEqual, b, zero)), zero, p);
}
Id Translator::product(const Alu& i, uint32_t a, uint32_t b) { return product(operand_f(i, a), operand_f(i, b), plain_number(i, a) || plain_number(i, b)); }

// DOT4, MAX4 and CUBE take one instruction in each vector unit and give one result, or in CUBE four.
Translator::Result Translator::reduce(const Group& g, uint32_t op, uint32_t channel) {
    std::array<const Alu*, 4> part{};
    for (const Alu& i : g.instructions) if (!i.three && i.op == op && i.unit < 4) part[i.unit] = &i;
    for (const Alu* p : part) if (!p) stop("%s is not in all four vector units of its group", alu_info(false, op)->name);
    if (op == op2::CUBE) {
        // The operands are (z, z, x, y) and (y, x, z, z) of the direction.
        const Id x = operand_f(*part[1], 1), y = operand_f(*part[0], 1), z = operand_f(*part[0], 0), zero = c_.f(0);
        const Id ax = c_.glsl_f(GFAbs, {x}), ay = c_.glsl_f(GFAbs, {y}), az = c_.glsl_f(GFAbs, {z});
        const Id by_z = c_.and_b(c_.op_b(OpFOrdGreaterThanEqual, az, ax), c_.op_b(OpFOrdGreaterThanEqual, az, ay));
        const Id by_y = c_.op_b(OpFOrdGreaterThanEqual, ay, ax);
        const auto choose = [&](Id for_z, Id for_y, Id for_x) { return Result{c_.select_f(by_z, for_z, c_.select_f(by_y, for_y, for_x)), true}; };
        const auto negative = [&](Id v) { return c_.op_b(OpFOrdLessThan, v, zero); };
        const auto minus = [&](Id v) { return c_.op_f(OpFNegate, v); };
        switch (channel) {
            case 0: return choose(minus(y), c_.select_f(negative(y), minus(z), z), minus(y));                                                    // t
            case 1: return choose(c_.select_f(negative(z), minus(x), x), x, c_.select_f(negative(x), z, minus(z)));                              // s
            case 2: { const Id major = choose(z, y, x).value; return {c_.op_f(OpFMul, major, c_.f(2)), true}; }                                  // twice the major axis
            default: return choose(c_.select_f(negative(z), c_.f(5), c_.f(4)), c_.select_f(negative(y), c_.f(3), c_.f(2)), c_.select_f(negative(x), c_.f(1), c_.f(0)));    // the face
        }
    }
    if (op == op2::MAX4) {
        Id v = operand_f(*part[0], 0);
        for (uint32_t n = 1; n < 4; ++n) {
            const Id next = operand_f(*part[n], 0);
            v = c_.select_f(c_.op_b(OpFOrdGreaterThanEqual, v, next), v, next);
        }
        return {v, true};
    }
    Id sum = 0;
    for (const Alu* p : part) {
        const Id t = op == op2::DOT4 ? product(*p, 0, 1) : c_.op_f(OpFMul, operand_f(*p, 0), operand_f(*p, 1));
        sum = sum ? c_.op_f(OpFAdd, sum, t) : t;
    }
    return {sum, true};
}

}  // namespace nue::legacy::wiiu::latte::translation
