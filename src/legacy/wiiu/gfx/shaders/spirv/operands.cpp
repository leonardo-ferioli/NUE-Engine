// Operands of arithmetic: registers, constants, windows of uniform blocks, results of the group before.
#include "shaders/spirv/translator.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace nue::legacy::wiiu::latte::translation {

static constexpr uint32_t kNoConstant = 0x7FFFFFFF;        // what the console reads where there is no constant: a NaN

// Registers are indexed with AR.x whatever the instruction names; only constants look at the other three.
Id Translator::index_of(const Alu& i) {
    if (i.index == 4) return loop_index();
    if (i.index > 4) stop("an operand is indexed across threads (INDEX_GLOBAL)");
    return c_.as_i(c_.load(address_[i.index]));
}

Id Translator::window(const Kcache& k, uint32_t n, uint32_t channel, Id offset) {
    if (!k.mode) stop("an operand is in a window of constants that the clause has not opened");
    Block& b = block(ConstantUse::UniformBlock, k.bank, uses_.blocks[k.bank]);
    const uint32_t vec4s = k.mode == 1 ? 16 : 32, first = k.line * 16u;
    if (!offset && k.mode != 3) {
        if (n >= vec4s) return c_.u(kNoConstant);
        return block_word(b, c_.u(first + n), channel);
    }
    // The window itself moves with aL in mode 3, by whole lines.
    Id line = c_.i(int32_t(first));
    if (k.mode == 3) line = c_.op_i(OpIAdd, line, c_.op_i(OpBitwiseAnd, loop_index(), c_.i(~15)));
    const Id at = c_.op_i(OpIAdd, c_.i(int32_t(first + n)), offset ? offset : c_.i(0));
    const Id vec4 = offset ? at : c_.op_i(OpIAdd, line, c_.i(int32_t(n)));
    const Id inside = c_.op_b(OpULessThan, c_.i_bits(c_.op_i(OpISub, vec4, line)), c_.u(vec4s));
    const Id place = c_.glsl_u(GUMin, {c_.i_bits(vec4), c_.u(b.vec4s - 1)});
    return c_.select_u(inside, block_word(b, place, channel), c_.u(kNoConstant));
}

Id Translator::uniform_register(uint32_t n, uint32_t channel, Id offset) {
    Block& b = block(ConstantUse::UniformRegisters, 0, uses_.file);
    if (!offset) return block_word(b, c_.u(n), channel);
    const Id at = c_.i_bits(c_.op_i(OpIAdd, c_.i(int32_t(n)), offset));
    return c_.select_u(c_.op_b(OpULessThan, at, c_.u(256)), block_word(b, c_.glsl_u(GUMin, {at, c_.u(255)}), channel), c_.u(kNoConstant));
}

Id Translator::raw_operand(const Alu& i, uint32_t n) {
    const Operand& o = i.source[n];
    if (o.select < source::KCACHE0) {
        if (!o.relative) return read_register(o.select, o.channel);
        return read_indexed(o.select, i.index == 4 ? loop_index() : i.index > 4 ? index_of(i) : c_.as_i(c_.load(address_[0])), o.channel);
    }
    if (o.select < source::KCACHE_END) {
        const uint32_t bank = o.select >= source::KCACHE1;
        return window(clause_->kcache[bank], o.select - (bank ? source::KCACHE1 : source::KCACHE0), o.channel, o.relative ? index_of(i) : 0);
    }
    if (o.select >= source::FILE) return uniform_register(o.select - source::FILE, o.channel, o.relative ? index_of(i) : 0);
    switch (o.select) {
        case source::ZERO: return c_.u(0);
        case source::ONE: return c_.u(0x3F800000);
        case source::ONE_INT: return c_.u(1);
        case source::MINUS_ONE_INT: return c_.u(0xFFFFFFFF);
        case source::HALF: return c_.u(0x3F000000);
        case source::LITERAL: return c_.u(o.literal);
        case source::PV: return pv_[o.channel] ? pv_[o.channel] : c_.u(0);     // a unit that did nothing leaves no result: undefined on the console
        case source::PS: return ps_ ? ps_ : c_.u(0);
        case source::ONE_DOUBLE_LOW: case source::HALF_DOUBLE_LOW: return c_.u(0);
        case source::ONE_DOUBLE_HIGH: return c_.u(0x3FF00000);
        case source::HALF_DOUBLE_HIGH: return c_.u(0x3FE00000);
        default: stop("operand %u of an instruction does not exist", o.select);
    }
}

Id Translator::operand_f(const Alu& i, uint32_t n) {
    const Operand& o = i.source[n];
    if (o.select >= source::ZERO && o.select <= source::LITERAL) {             // a constant is written with its sign
        uint32_t v = o.select == source::ONE ? 0x3F800000u : o.select == source::HALF ? 0x3F000000u : o.select == source::LITERAL ? o.literal : o.select == source::ONE_INT ? 1u :
                     o.select == source::MINUS_ONE_INT ? 0xFFFFFFFFu : 0u;
        if (o.absolute) v &= 0x7FFFFFFF;
        if (o.negate) v ^= 0x80000000;
        return c_.f(std::bit_cast<float>(v));
    }
    Id v = c_.as_f(raw_operand(i, n));
    if (o.absolute) v = c_.glsl_f(GFAbs, {v});
    if (o.negate) v = c_.op_f(OpFNegate, v);
    return v;
}

// The signs belong to floats. On an integer they do what they do to a float's bits.
Id Translator::operand_u(const Alu& i, uint32_t n) {
    const Operand& o = i.source[n];
    Id v = raw_operand(i, n);
    if (o.absolute) v = c_.op_u(OpBitwiseAnd, v, c_.u(0x7FFFFFFF));
    if (o.negate) v = c_.op_u(OpBitwiseXor, v, c_.u(0x80000000));
    return v;
}

bool Translator::plain_number(const Alu& i, uint32_t n) {
    const Operand& o = i.source[n];
    if (o.select == source::ONE || o.select == source::HALF) return true;
    if (o.select != source::LITERAL) return false;
    const float v = std::bit_cast<float>(o.literal);
    return std::isfinite(v) && v != 0;
}

}  // namespace nue::legacy::wiiu::latte::translation
