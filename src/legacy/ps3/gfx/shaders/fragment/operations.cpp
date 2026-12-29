// What each operation works out. Results are as the NV_fragment_program and NV_fragment_program2 specifications have them, which describe this hardware's own family.
#include "shaders/fragment/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

void Translator::kill(Id when) {
    // The pixel lives on until the program's end: its neighbours take their derivatives from it.
    if (!killed_) killed_ = w_.register_of(w_.t_uint());
    w_.store(killed_, w_.pure(OpSelect, w_.t_uint(), {when, w_.u32(1), w_.load(w_.t_uint(), killed_)}));
}

void Translator::operate(const Instruction& in) {
    if (!name(in.op)) fail("operation " + std::to_string(uint32_t(in.op)) + " in slot " + std::to_string(in.slot));
    if (in.op == Op::NOP || in.op == Op::FENCT || in.op == Op::FENCB) return;
    if (in.op == Op::KIL) {
        const Id go = taken(in);
        kill(go ? go : w_.constant(OpConstantTrue, w_.t_bool(), {}));
        return;
    }
    const Id pass = is_conditional(in) ? condition(in) : 0;
    if (!is_pack(in.op)) { write(in, adjust(in, compute(in)), pass); return; }
    if (in.destination_half && !in.no_destination) fail(std::string(name(in.op)) + " to a half register in slot " + std::to_string(in.slot));
    const Id word = pack(in), words = w_.construct(w_.uints(), {word, word, word, word});
    if (!in.no_destination) registers_.write_bits(in.destination, words, in.mask, pass);
    if (in.sets_condition) registers_.write_variable(condition_register(in.condition_written), w_.floats(), w_.from_bits(words), in.mask, pass);
}

Id Translator::compute(const Instruction& in) {
    if (is_texture(in.op)) return lookup(in);
    if (is_unpack(in.op)) return unpack(in);
    const uint32_t read = sources_read(in.op);
    const Id a = read & 1 ? source(in, 0) : 0, b = read & 2 ? source(in, 1) : 0, c = read & 4 ? source(in, 2) : 0;
    const Id one = w_.f32(1), zero = w_.f32(0);
    const auto comparison = [&](uint32_t op) { return w_.one_or_zero(w_.compare(op, a, b)); };
    const auto x = [&](Id v) { return w_.part(v, 0); };
    const auto of_x = [&](uint32_t function) { return w_.spread(w_.ext(function, w_.t_float(), {x(a)})); };
    switch (in.op) {
        case Op::MOV: return a;
        case Op::MUL: return w_.multiply(a, b);
        case Op::ADD: return w_.add(a, b);
        case Op::MAD: return w_.add(w_.multiply(a, b), c);
        case Op::DP2: return w_.spread(w_.dot(a, b, 2));
        case Op::DP2A: return w_.spread(w_.add(w_.dot(a, b, 2), x(c), 1));
        case Op::DP3: return w_.spread(w_.dot(a, b, 3));
        case Op::DP4: return w_.spread(w_.dot(a, b, 4));
        case Op::DST: return w_.join(one, w_.multiply(w_.part(a, 1), w_.part(b, 1), 1), w_.part(a, 2), w_.part(b, 3));
        case Op::MIN: return minimum(w_, a, b);
        case Op::MAX: return maximum(w_, a, b);
        case Op::SLT: return comparison(OpFOrdLessThan);
        case Op::SGE: return comparison(OpFOrdGreaterThanEqual);
        case Op::SLE: return comparison(OpFOrdLessThanEqual);
        case Op::SGT: return comparison(OpFOrdGreaterThan);
        case Op::SNE: return comparison(OpFUnordNotEqual);
        case Op::SEQ: return comparison(OpFOrdEqual);
        case Op::STR: return w_.number(1);
        case Op::SFL: return w_.number(0);
        case Op::FRC: return w_.subtract(a, w_.ext(GFloor, w_.floats(), {a}));
        case Op::FLR: return w_.ext(GFloor, w_.floats(), {a});
        case Op::DDX: return w_.op_id(OpDPdx, w_.floats(), {a});
        case Op::DDY: return w_.op_id(OpDPdy, w_.floats(), {a});
        case Op::RCP: return w_.spread(w_.divide(one, x(a), 1));
        case Op::RSQ: return w_.spread(reciprocal_root(w_, x(a), false));
        case Op::EX2: return of_x(GExp2);
        case Op::LG2: return w_.spread(logarithm(w_, x(a)));
        case Op::SIN: return of_x(GSin);
        case Op::COS: return of_x(GCos);
        case Op::POW: return w_.spread(power(w_, x(a), x(b)));
        case Op::LRP: return w_.add(w_.multiply(a, b), w_.multiply(w_.subtract(w_.number(1), a), c));
        case Op::LIT: return lit(w_, a);
        case Op::LIF: {                                                   // the last part of LIT, when the exponential's argument is known
            const Id y = w_.part(a, 1);
            return w_.join(one, y, w_.choose(w_.compare(OpFOrdGreaterThan, y, zero, 1), w_.ext(GExp2, w_.t_float(), {w_.part(a, 3)}), zero, 1), one);
        }
        case Op::NRM: {                                                   // of a vector without a length it leaves the zeros
            const Id square = w_.dot(a, a, 3), factor = reciprocal_root(w_, square, false);
            const Id scaled = w_.multiply(a, w_.spread(w_.choose(w_.compare(OpFOrdEqual, square, zero, 1), zero, factor, 1)));
            return w_.swizzle(scaled, {0, 1, 2, 2});
        }
        case Op::DIV: return w_.divide(a, w_.spread(x(b)));
        case Op::DIVSQ: {                                                 // a / sqrt(|b.x|); 0 stays 0, whatever it is divided by
            const Id quotient = w_.multiply(a, w_.spread(reciprocal_root(w_, x(b), false)));
            return w_.choose(w_.compare(OpFOrdEqual, a, w_.number(0)), w_.number(0), quotient);
        }
        case Op::RFL: {                                                   // b mirrored at the axis a, which need not have the length 1
            const Id factor = w_.divide(w_.multiply(w_.f32(2), w_.dot(a, b, 3), 1), w_.dot(a, a, 3), 1);
            return w_.subtract(w_.multiply(w_.spread(factor), a), b);
        }
        case Op::BEM: {                                                   // a.xy moved by b through a matrix of two rows
            const Id moved = w_.add(w_.multiply(w_.swizzle(b, {0, 0, 0, 0}), w_.swizzle(c, {0, 2, 0, 2})), w_.multiply(w_.swizzle(b, {1, 1, 1, 1}), w_.swizzle(c, {1, 3, 1, 3})));
            return w_.add(w_.swizzle(a, {0, 1, 0, 1}), moved);
        }
        default: fail("operation " + std::string(name(in.op)) + " in slot " + std::to_string(in.slot));
    }
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
