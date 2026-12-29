#include "pixel.hpp"

#include <string>

namespace nue::legacy::raster::spirv {

namespace {

class Translator {
public:
    Translator(const PixelProgram& program, PixelModule& made) : program_(program), made_(made) {}

    void run() {
        declare();
        for (const Operation& o : program_.operations) operation(o);
        end();
        if (depth_out_) made_.words = w_.finish(Model::pixel, {Mode::origin_upper_left, Mode::depth_replacing});
        else made_.words = w_.finish(Model::pixel, {Mode::origin_upper_left});
    }

private:
    // The varyings are declared whether they are read or not: Direct3D wants the inputs of this stage to begin like the outputs of the one before.
    void declare() {
        four_ = w_.type_floats(4);
        static const char* const names[kVaryings] = {"v_color0", "v_color1", "v_texcoord", "v_extra"};
        for (uint32_t n = 0; n < kVaryings; ++n) varyings_[n] = w_.located(Storage::input, four_, n, names[n]);
        color_out_ = w_.located(Storage::output, four_, 0, "o_color");
        if (program_.writes_depth || made_.bias) depth_out_ = w_.built_in(Storage::output, w_.type_float(), BuiltIn::frag_depth, "gl_FragDepth");
        if (const uint32_t count = made_.vectors()) block_ = w_.block(kPixelBlock, count, kPixelBlockName);
        const Id image = w_.type(Code::type_image, {w_.type_float(), 1, 0, 0, 0, 1, 0}), sampler = w_.type(Code::type_sampler, {});       // two dimensions, no depth comparison, no layers, one sample, read with samplers
        for (uint32_t n = 0; n < kStages; ++n) {
            if (made_.stages() >> n & 1) textures_[n] = bound(image, kFirstTexture + n, "s_tex" + std::to_string(n));
            if (made_.sampled >> n & 1) samplers_[n] = bound(sampler, kFirstSampler + n, "s_tex" + std::to_string(n) + "Sampler");
        }
        image_ = image;
        sampler_ = sampler;
    }
    Id bound(Id type, uint32_t binding, const std::string& name) {
        const Id made = w_.variable(Storage::uniform_constant, type, name);
        w_.decorate(made, Decoration::descriptor_set, {0});
        w_.decorate(made, Decoration::binding, {binding});
        return made;
    }

    // ---- operands

    Id fragment_place() {
        if (!place_) place_ = w_.load(four_, w_.built_in(Storage::input, four_, BuiltIn::frag_coord, "gl_FragCoord"));
        return place_;
    }
    // The depth of the triangle with the bias that this module adds.
    Id biased_depth() {
        const Id depth = lane(fragment_place(), 2);
        if (!made_.bias) return depth;
        const Id one = w_.type_float();
        return cut(w_.value(Code::f_add, one, {depth, lane(w_.block_vector(block_, made_.bias_at()), 0)}));
    }
    Id position() {
        if (position_) return position_;
        const Id place = fragment_place();
        position_ = made_.bias ? w_.value(Code::composite_construct, four_, {lane(place, 0), lane(place, 1), biased_depth(), lane(place, 3)}) : place;
        return position_;
    }
    // The colour that the pass had at this pixel when the draw began.
    Id target() {
        if (target_) return target_;
        const Id both = w_.value(Code::vector_shuffle, w_.type_floats(2), {fragment_place(), place_, 0, 1});
        target_ = w_.value(Code::image_fetch, four_, {w_.load(image_, textures_[kTargetStage]), w_.value(Code::convert_f_to_s, w_.type_ints(2), {both}), kImageOperandLod, w_.int_value(0)});
        return target_;
    }
    Id source(const Operand& o) {
        switch (o.source) {
            case Source::temp: return temps_[o.index];
            case Source::color0: return varying(kColor0);
            case Source::color1: return varying(kColor1);
            case Source::texcoord: return varying(kTexcoord);
            case Source::extra: return varying(kExtra);
            case Source::position: return position();
            case Source::constant: return w_.block_vector(block_, o.index);
            case Source::immediate: {
                const Float4& v = program_.immediates[o.index];
                return w_.reals(v.x, v.y, v.z, v.w);
            }
            case Source::target: return target();
        }
        return w_.reals(0, 4);
    }
    Id varying(uint32_t n) {
        if (!loaded_[n]) loaded_[n] = w_.load(four_, varyings_[n]);
        return loaded_[n];
    }
    Id read(const Operand& o) {
        Id v = source(o);
        if (o.lanes[0] != 0 || o.lanes[1] != 1 || o.lanes[2] != 2 || o.lanes[3] != 3) v = w_.value(Code::vector_shuffle, four_, {v, v, o.lanes[0], o.lanes[1], o.lanes[2], o.lanes[3]});
        if (o.absolute) v = w_.call(Function::absolute, four_, {v});
        if (o.negate) v = w_.value(Code::f_negate, four_, {v});
        return v;
    }

    // ---- pieces

    Id lane(Id v, uint32_t n) { return w_.value(Code::composite_extract, w_.type_float(), {v, n}); }
    Id cut(Id one) {                                           // to 0..1; what is not a number becomes 0
        const Id type = w_.type_float();
        return w_.call(Function::n_min, type, {w_.call(Function::n_max, type, {one, w_.real(0)}), w_.real(1)});
    }
    Id floor(Id v) { return w_.call(Function::floor, four_, {v}); }
    Id ones_where(Code comparison, Id a, Id b) { return w_.value(Code::select, four_, {w_.value(comparison, w_.type_bools(4), {a, b}), w_.reals(1, 4), w_.reals(0, 4)}); }
    // A lane that holds a whole number: to the nearest, half to even; what is below 0 or not a number is 0, and too much is the largest number that a float has below 2^32.
    Id whole(Id v) {
        const Id nearest = w_.call(Function::round_even, four_, {v}), above = w_.call(Function::n_max, four_, {nearest, w_.reals(0, 4)});
        return w_.value(Code::convert_f_to_u, w_.type_uints(4), {w_.call(Function::n_min, four_, {above, w_.reals(4294967040.0f, 4)})});
    }
    Id shifted(Code direction, Id a, Id b) {                   // by 32 and more: 0. The hardware's own answer for that is not the same everywhere
        const Id uints = w_.type_uints(4), v = whole(a), by = whole(b);
        const Id moved = as_float(w_.value(direction, uints, {v, w_.value(Code::bitwise_and, uints, {by, w_.uint_values(31, 4)})}));
        return w_.value(Code::select, four_, {w_.value(Code::u_less_than, w_.type_bools(4), {by, w_.uint_values(32, 4)}), moved, w_.reals(0, 4)});
    }
    Id as_float(Id uints) { return w_.value(Code::convert_u_to_f, four_, {uints}); }
    Id dot(Id a, Id b, uint32_t lanes) {
        if (lanes == 3) {
            a = w_.value(Code::vector_shuffle, w_.type_floats(3), {a, a, 0, 1, 2});
            b = w_.value(Code::vector_shuffle, w_.type_floats(3), {b, b, 0, 1, 2});
        }
        const Id sum = w_.value(Code::dot, w_.type_float(), {a, b});
        return w_.value(Code::composite_construct, four_, {sum, sum, sum, sum});
    }

    Id sample(const Operation& o) {
        const Id at = read(o.a), both = w_.value(Code::vector_shuffle, w_.type_floats(2), {at, at, 0, 1});
        const Id texture = w_.value(Code::sampled_image, w_.type(Code::type_sampled_image, {image_}), {w_.load(image_, textures_[o.sampler]), w_.load(sampler_, samplers_[o.sampler])});
        if (o.op == Op::sample) return w_.value(Code::image_sample_implicit_lod, four_, {texture, both});
        return w_.value(Code::image_sample_explicit_lod, four_, {texture, both, kImageOperandLod, lane(at, 2)});
    }

    // The nearest whole number, as an int from -1 to `top`: both ends are outside of every texture.
    Id nearest_whole(Id one, float top) {
        const Id type = w_.type_float(), nearest = w_.call(Function::round_even, type, {one});
        return w_.value(Code::convert_f_to_s, w_.type_ints(1), {w_.call(Function::n_min, type, {w_.call(Function::n_max, type, {nearest, w_.real(-1)}), w_.real(top)})});
    }
    Id fetch(const Operation& o) {
        const Id at = read(o.a), type = w_.type_ints(1), truth = w_.type_bools(1), zero = w_.int_value(0);
        const Id size = w_.block_vector(block_, size_at(o.sampler)), x = nearest_whole(lane(at, 0), 65536), y = nearest_whole(lane(at, 1), 65536), level = nearest_whole(lane(at, 2), 31);
        const Id levels = w_.value(Code::convert_f_to_s, type, {lane(size, 2)}), low = w_.call(Function::s_max, type, {level, zero});
        auto inside = [&](Id v, Id end) { return w_.value(Code::logical_and, truth, {w_.value(Code::s_greater_than_equal, truth, {v, zero}), w_.value(Code::s_less_than, truth, {v, end})}); };
        auto extent = [&](uint32_t n) {
            const Id whole_picture = w_.value(Code::convert_f_to_s, type, {lane(size, n)});
            return w_.call(Function::s_max, type, {w_.value(Code::shift_right_arithmetic, type, {whole_picture, low}), w_.int_value(1)});
        };
        const Id width = extent(0), height = extent(1);
        const Id there = w_.value(Code::logical_and, truth, {w_.value(Code::logical_and, truth, {inside(x, width), inside(y, height)}), inside(level, levels)});
        // Where it is not there, texel 0 is read and thrown away: reading outside is not defined on every host.
        auto safe = [&](Id v) { return w_.value(Code::select, type, {there, v, zero}); };
        const Id place = w_.value(Code::composite_construct, w_.type_ints(2), {safe(x), safe(y)});
        const Id texel = w_.value(Code::image_fetch, four_, {w_.load(image_, textures_[o.sampler]), place, kImageOperandLod, safe(level)});
        return w_.value(Code::select, four_, {w_.value(Code::composite_construct, w_.type_bools(4), {there, there, there, there}), texel, w_.reals(0, 4)});
    }
    uint32_t size_at(uint32_t texture) const {
        uint32_t at = made_.constants;
        for (uint32_t n = 0; n < texture; ++n) at += made_.sized >> n & 1;
        return at;
    }

    // ---- operations

    void operation(const Operation& o) {
        if (o.op == Op::discard) {
            const Id now = w_.value(Code::f_unord_not_equal, w_.type_bools(1), {lane(read(o.a), 0), w_.real(0)});
            gone_ = gone_ ? w_.value(Code::logical_or, w_.type_bools(1), {gone_, now}) : now;
            return;
        }
        temps_[o.result] = result(o);
    }
    Id result(const Operation& o) {
        auto of = [&](Code code) { const Id a = read(o.a), b = read(o.b); return w_.value(code, four_, {a, b}); };
        auto call = [&](Function f) { return w_.call(f, four_, {read(o.a)}); };
        auto call_two = [&](Function f) { const Id a = read(o.a), b = read(o.b); return w_.call(f, four_, {a, b}); };
        auto compare = [&](Code code) { const Id a = read(o.a), b = read(o.b); return ones_where(code, a, b); };
        auto bits = [&](Code code) { const Id a = whole(read(o.a)), b = whole(read(o.b)); return as_float(w_.value(code, w_.type_uints(4), {a, b})); };
        switch (o.op) {
            case Op::mov: return read(o.a);
            case Op::add: return of(Code::f_add);
            case Op::sub: return of(Code::f_sub);
            case Op::mul: return of(Code::f_mul);
            case Op::mad: { const Id product = of(Code::f_mul), c = read(o.c); return w_.value(Code::f_add, four_, {product, c}); }
            case Op::div: return of(Code::f_div);
            case Op::min: return call_two(Function::n_min);
            case Op::max: return call_two(Function::n_max);
            case Op::floor: return floor(read(o.a));
            case Op::fract: { const Id a = read(o.a); return w_.value(Code::f_sub, four_, {a, floor(a)}); }
            case Op::round: return call(Function::round_even);
            case Op::sqrt: return call(Function::sqrt);
            case Op::exp2: return call(Function::exp2);
            case Op::log2: return call(Function::log2);
            case Op::dot3: { const Id a = read(o.a), b = read(o.b); return dot(a, b, 3); }
            case Op::dot4: { const Id a = read(o.a), b = read(o.b); return dot(a, b, 4); }
            case Op::less: return compare(Code::f_ord_less_than);
            case Op::less_equal: return compare(Code::f_ord_less_than_equal);
            case Op::equal: return compare(Code::f_ord_equal);
            case Op::not_equal: return compare(Code::f_unord_not_equal);
            case Op::select: {
                const Id a = read(o.a), yes = read(o.b), no = read(o.c);
                return w_.value(Code::select, four_, {w_.value(Code::f_unord_not_equal, w_.type_bools(4), {a, w_.reals(0, 4)}), yes, no});
            }
            case Op::band: return bits(Code::bitwise_and);
            case Op::bor: return bits(Code::bitwise_or);
            case Op::bxor: return bits(Code::bitwise_xor);
            case Op::shl: { const Id a = read(o.a), b = read(o.b); return shifted(Code::shift_left_logical, a, b); }
            case Op::shr: { const Id a = read(o.a), b = read(o.b); return shifted(Code::shift_right_logical, a, b); }
            case Op::sample: case Op::sample_level: return sample(o);
            case Op::fetch: return fetch(o);
            case Op::discard: case Op::count: break;
        }
        return w_.reals(0, 4);
    }

    // A pixel that is thrown away goes at the end: a texture that is read after `discard` needs its neighbours, which would be gone.
    void end() {
        const Id color = read(program_.color), depth = !depth_out_ ? 0 : program_.writes_depth ? cut(lane(read(program_.depth), 0)) : biased_depth();
        if (gone_) {
            const Id away = w_.id(), stays = w_.id();
            w_.act(Code::selection_merge, {stays, 0});
            w_.act(Code::branch_conditional, {gone_, away, stays});
            w_.act(Code::label, {away});
            w_.act(Code::kill, {});
            w_.act(Code::label, {stays});
        }
        w_.store(color_out_, color);
        if (depth_out_) w_.store(depth_out_, depth);
    }

    const PixelProgram& program_;
    PixelModule& made_;
    Writer w_;
    Id four_ = 0, image_ = 0, sampler_ = 0, block_ = 0, color_out_ = 0, depth_out_ = 0, place_ = 0, position_ = 0, target_ = 0, gone_ = 0;
    Id varyings_[kVaryings] = {}, loaded_[kVaryings] = {}, textures_[kStages] = {}, samplers_[kStages] = {}, temps_[PixelProgram::kMaxTemps] = {};
};

}  // namespace

uint32_t PixelModule::bias_at() const {
    uint32_t at = constants;
    for (uint32_t n = 0; n < PixelProgram::kMaxSamplers; ++n) at += sized >> n & 1;
    return at;
}

PixelModule translate(const PixelProgram& program, bool bias) {
    PixelModule made;
    made.constants = program.constants();
    made.bias = bias;
    for (const Operation& o : program.operations) {
        if (o.op == Op::sample || o.op == Op::sample_level) made.sampled |= uint16_t(1u << o.sampler);
        if (o.op == Op::fetch) {
            made.fetched |= uint16_t(1u << o.sampler);
            made.sized |= uint8_t(1u << o.sampler);
        }
    }
    if (program.reads_target()) made.fetched |= uint16_t(1u << kTargetStage);
    Translator(program, made).run();
    return made;
}

}  // namespace nue::legacy::raster::spirv
