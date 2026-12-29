// The two units. Results are as the NV_vertex_program, NV_vertex_program2 and NV_vertex_program3 specifications have them, which describe this hardware's ancestors and
// its own family; README.md lists what no document says.
#include "shaders/vertex/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::vertex {
using namespace spirv;

void Translator::operate(const Instruction& in) {
    if (!name(in.vector)) fail("vector operation " + std::to_string(uint32_t(in.vector)));
    if (!name(in.scalar)) fail("scalar operation " + std::to_string(uint32_t(in.scalar)));
    const bool vector = in.vector != Vector::NOP, scalar = in.scalar != Scalar::NOP && flow(in) == Flow::None;
    if (!vector && !scalar) return;
    const bool to_address = in.vector == Vector::ARL || in.vector == Vector::ARR || in.vector == Vector::ARA, stacks = in.scalar == Scalar::PSH || in.scalar == Scalar::POP;
    // Everything is read before anything is written.
    const Id pass = in.tests && in.condition != 7 ? condition(in) : 0;
    const Id first = vector && !to_address ? vector_unit(in) : 0, second = scalar && !stacks ? scalar_unit(in) : 0;
    if (stacks) address_stack(in, pass);
    if (to_address) address_unit(in, pass);
    if (first) write(in, first, true, pass);
    if (second) write(in, second, false, pass);
}

Id Translator::vector_unit(const Instruction& in) {
    const uint32_t read = sources_read(in.vector);
    const Id a = read & 1 ? source(in, 0) : 0, b = read & 2 ? source(in, 1) : 0, c = read & 4 ? source(in, 2) : 0;
    const auto comparison = [&](uint32_t op) { return w_.one_or_zero(w_.compare(op, a, b)); };
    switch (in.vector) {
        case Vector::MOV: return a;
        case Vector::MUL: return w_.multiply(a, b);
        case Vector::ADD: return w_.add(a, c);
        case Vector::MAD: return w_.add(w_.multiply(a, b), c);
        case Vector::DP3: return w_.spread(w_.dot(a, b, 3));
        case Vector::DPH: return w_.spread(w_.add(w_.dot(a, b, 3), w_.part(b, 3), 1));
        case Vector::DP4: return w_.spread(w_.dot(a, b, 4));
        case Vector::DST: return w_.join(w_.f32(1), w_.multiply(w_.part(a, 1), w_.part(b, 1), 1), w_.part(a, 2), w_.part(b, 3));
        case Vector::MIN: return minimum(w_, a, b);
        case Vector::MAX: return maximum(w_, a, b);
        case Vector::SLT: return comparison(OpFOrdLessThan);
        case Vector::SGE: return comparison(OpFOrdGreaterThanEqual);
        case Vector::SEQ: return comparison(OpFOrdEqual);
        case Vector::SGT: return comparison(OpFOrdGreaterThan);
        case Vector::SLE: return comparison(OpFOrdLessThanEqual);
        case Vector::SNE: return comparison(OpFUnordNotEqual);
        case Vector::SFL: return w_.number(0);
        case Vector::STR: return w_.number(1);
        case Vector::FRC: return w_.subtract(a, w_.ext(GFloor, w_.floats(), {a}));
        case Vector::FLR: return w_.ext(GFloor, w_.floats(), {a});
        case Vector::SSG: {
            const Id zero = w_.number(0);
            return w_.choose(w_.compare(OpFOrdGreaterThan, a, zero), w_.number(1), w_.choose(w_.compare(OpFOrdLessThan, a, zero), w_.number(-1), zero));
        }
        case Vector::TXL: return lookup(in);
        default: fail(std::string("vector operation ") + name(in.vector));
    }
}

Id Translator::scalar_unit(const Instruction& in) {
    const Id s = source(in, 2), x = w_.part(s, 0), one = w_.f32(1);
    const auto whole = [&](Id v) { return w_.ext(GFloor, w_.t_float(), {v}); };
    switch (in.scalar) {
        case Scalar::MOV: return s;                                       // the scalar unit moves all four
        case Scalar::RCP: return w_.spread(w_.divide(one, x, 1));
        case Scalar::RCC: {                                               // the reciprocal, neither infinite nor 0
            const Id r = w_.divide(one, x, 1), sign = w_.pure(OpBitwiseAnd, w_.t_uint(), {w_.bits_of(r, 1), w_.u32(0x80000000)});
            const Id size = w_.ext(GNClamp, w_.t_float(), {w_.absolute(r, 1), w_.f32(5.42101e-20f), w_.f32(1.884467e+19f)});
            return w_.spread(w_.from_bits(w_.pure(OpBitwiseOr, w_.t_uint(), {w_.bits_of(size, 1), sign}), 1));
        }
        case Scalar::RSQ: return w_.spread(reciprocal_root(w_, x, true));
        case Scalar::LG2: return w_.spread(logarithm(w_, x));
        case Scalar::EX2: return w_.spread(w_.ext(GExp2, w_.t_float(), {x}));
        case Scalar::SIN: return w_.spread(w_.ext(GSin, w_.t_float(), {x}));
        case Scalar::COS: return w_.spread(w_.ext(GCos, w_.t_float(), {x}));
        case Scalar::LIT: return lit(w_, s);
        case Scalar::EXP: {                                               // 2^x in two factors, and whole
            const Id low = whole(x);
            return w_.join(w_.ext(GExp2, w_.t_float(), {low}), w_.subtract(x, low, 1), w_.ext(GExp2, w_.t_float(), {x}), one);
        }
        case Scalar::LOG: {                                               // the exponent and the mantissa of |x|, and its logarithm
            const Id bits = w_.pure(OpBitwiseAnd, w_.t_uint(), {w_.bits_of(x, 1), w_.u32(0x7FFFFFFF)});
            const Id exponent = w_.subtract(w_.pure(OpConvertUToF, w_.t_float(), {w_.pure(OpShiftRightLogical, w_.t_uint(), {bits, w_.u32(23)})}), w_.f32(127), 1);
            const Id mantissa = w_.from_bits(w_.pure(OpBitwiseOr, w_.t_uint(), {w_.pure(OpBitwiseAnd, w_.t_uint(), {bits, w_.u32(0x7FFFFF)}), w_.u32(0x3F800000)}), 1);
            const Id log = logarithm(w_, w_.absolute(x, 1)), zero = w_.compare(OpFOrdEqual, x, w_.f32(0), 1);
            return w_.join(w_.choose(zero, log, exponent, 1), w_.choose(zero, one, mantissa, 1), log, one);
        }
        default: fail(std::string("scalar operation ") + name(in.scalar));
    }
}

// Address registers hold whole numbers. ARL takes the next lower one, ARR the nearest; ARA adds the last two components of a register to the first two.
void Translator::address_unit(const Instruction& in, Id pass) {
    Id value = 0;
    if (in.vector == Vector::ARA) {
        const Id before = w_.load(w_.ints(), address_register(in.address_register));
        value = w_.pure(OpIAdd, w_.ints(), {w_.shuffle(w_.ints(), before, before, 4, {0, 1, 0, 1}), w_.shuffle(w_.ints(), before, before, 4, {2, 3, 2, 3})});
    } else {
        const Id rounded = w_.ext(in.vector == Vector::ARL ? GFloor : GRoundEven, w_.floats(), {source(in, 0)});
        value = w_.pure(OpConvertFToS, w_.ints(), {limit(w_, rounded, 1048576)});                     // far outside of any index, and inside of what converts
    }
    if (in.vector_temp != kNoTemp) {
        if (in.vector_temp > 1) fail("address register " + std::to_string(in.vector_temp));
        write_masked(address_register(in.vector_temp), w_.ints(), value, in.vector_mask, pass);
    }
    if (in.updates || in.vector_temp == kNoTemp)
        write_masked(condition_register(in.condition_register), w_.floats(), w_.pure(OpConvertSToF, w_.floats(), {value}), in.vector_mask, pass);
}

void Translator::address_stack(const Instruction& in, Id pass) {
    const Id type = w_.t_uint(), one = w_.u32(1);
    if (!address_stack_) {
        address_stack_ = w_.register_of(w_.t_array(w_.ints(), kStack));
        address_depth_ = w_.register_of(type);
    }
    const auto place = [&](Id depth) { return w_.at(Private, w_.ints(), address_stack_, {w_.pure(OpBitwiseAnd, type, {depth, w_.u32(kStack - 1)})}); };
    const Id depth = w_.load(type, address_depth_), variable = address_register(in.address_register);
    if (in.scalar == Scalar::PSH) {
        w_.store(place(depth), w_.load(w_.ints(), variable));
        w_.store(address_depth_, w_.pure(OpIAdd, type, {depth, one}));
    } else {
        const Id less = w_.pure(OpISub, type, {depth, one});
        write_masked(variable, w_.ints(), w_.load(w_.ints(), place(less)), in.scalar_mask ? in.scalar_mask : 15, pass);
        w_.store(address_depth_, less);
    }
}

// Vertex units take the level from the coordinate's fourth component: there are no neighbours to work one out from.
Id Translator::lookup(const Instruction& in) {
    static constexpr uint32_t kCoordinates[4] = {2, 1, 3, 3};
    const uint32_t kind = key_.textures[in.texture] & (3 | kTextureTexels), n = kCoordinates[kind & 3];
    const Id at = source(in, 0);
    Id coordinate = w_.first(at, n);
    if (kind & kTextureTexels) coordinate = w_.multiply(coordinate, w_.first(resources_.uniform(TextureScale, w_.u32(in.texture)), n), n);
    return resources_.texel(in.texture, kind, OpImageSampleExplicitLod, coordinate, 0, IoLod, {w_.part(at, 3)});
}

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
