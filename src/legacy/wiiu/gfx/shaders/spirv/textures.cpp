// Texture instructions that give texels. Which kind of texture a unit has is in the key: the microcode does not say.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

const Translator::Shape& Translator::shape(const Texture& x) {
    static constexpr Shape kShapes[8] = {{1, 1, false, false, false}, {2, 2, false, false, false}, {3, 3, false, false, false}, {3, 2, false, true, false},
                                         {2, 1, true, false, false},  {3, 2, true, false, false},  {2, 2, false, false, true},  {3, 2, true, false, true}};
    return kShapes[x.dimension];
}

Four Translator::coordinates(const TextureFetch& t) {
    Four v{};
    for (uint32_t n = 0; n < 4; ++n) v[n] = t.from[n] < 4 ? read_maybe(t.source, t.source_relative, t.from[n]) : c_.u(t.from[n] == 5 ? 0x3F800000 : 0);
    return v;
}
Four Translator::numbers(const Four& bits) {
    Four v{};
    for (uint32_t n = 0; n < 4; ++n) v[n] = bits[n] ? c_.as_f(bits[n]) : 0;
    return v;
}

Id Translator::image(const Texture& x) { return c_.m.pure(OpLoad, x.type, {x.variable}); }
Id Translator::sampled(const Texture& x, uint32_t sampler_number, bool comparison) {
    Module& m = c_.m;
    const Id picture = image(x), state = m.pure(OpLoad, m.type(OpTypeSampler, {}), {sampler(sampler_number, comparison)});
    return m.op_id(OpSampledImage, m.type(OpTypeSampledImage, {x.type}), {picture, state});      // has to be in the block that uses it
}

// CUBE gave t and s from 1 to 2 (after the program's division and + 1.5) and the number of the face: x is s, y is t, z the face. A graphics card wants the direction back.
Id Translator::cube_direction(const Four& from) {
    const auto side = [&](Id v) { return c_.op_f(OpFSub, c_.op_f(OpFMul, v, c_.f(2)), c_.f(3)); };           // -1 to 1
    const auto minus = [&](Id v) { return c_.op_f(OpFNegate, v); };
    const Id s = side(from[0]), t = side(from[1]), face = c_.glsl_f(GRoundEven, {from[2]});
    const Id half = c_.op_f(OpFMul, face, c_.f(0.5f)), odd = c_.op_b(OpFOrdNotEqual, half, c_.glsl_f(GFloor, {half}));
    const Id sign = c_.select_f(odd, c_.f(-1), c_.f(1)), by_x = c_.op_b(OpFOrdLessThan, face, c_.f(1.5f)), by_y = c_.op_b(OpFOrdLessThan, face, c_.f(3.5f));
    const auto choose = [&](Id for_x, Id for_y, Id for_z) { return c_.select_f(by_x, for_x, c_.select_f(by_y, for_y, for_z)); };
    return c_.m.construct(c_.vec(c_.t_f, 3), {choose(sign, s, c_.op_f(OpFMul, sign, s)), choose(minus(t), sign, minus(t)),
                                              choose(minus(c_.op_f(OpFMul, sign, s)), c_.op_f(OpFMul, sign, t), sign)});
}

uint32_t Translator::size_count(const Texture& x) const { const Shape& s = shape(x); return s.cube ? 2 : s.coordinates; }
Id Translator::image_size(const Texture& x, Id level) {
    c_.m.capability(CapImageQuery);
    const Id type = c_.vec(c_.t_i, size_count(x));
    return shape(x).samples ? c_.m.pure(OpImageQuerySize, type, {image(x)}) : c_.m.pure(OpImageQuerySizeLod, type, {image(x), level});
}

// Coordinates count in textures or, one by one, in texels (COORD_TYPE). An offset may have half texels, which a graphics card does not know: then all of it is added here.
Id Translator::place(const TextureFetch& t, const Texture& x, const Four& from, bool with_layer) {
    const Shape& s = shape(x);
    if (s.cube) return cube_direction(from);
    const bool halves = (t.offset[0] | t.offset[1] | t.offset[2]) & 1;
    Module::Words parts;
    for (uint32_t n = 0; n < s.spatial; ++n) {
        const bool texels = !(t.normalized >> n & 1), moved = halves && t.offset[n];
        Id v = from[n];
        if (texels || moved) {
            const Id size = c_.op_f(OpConvertSToF, size_count(x) == 1 ? image_size(x, c_.i(0)) : c_.m.extract(c_.t_i, image_size(x, c_.i(0)), n));
            const Id offset = c_.f(float(t.offset[n]) * 0.5f);
            if (texels) v = c_.op_f(OpFDiv, moved ? c_.op_f(OpFAdd, v, offset) : v, size);
            else v = c_.op_f(OpFAdd, v, c_.op_f(OpFDiv, offset, size));
        }
        parts.push_back(v);
    }
    if (s.array && with_layer) parts.push_back(from[s.spatial]);
    return parts.size() == 1 ? parts[0] : c_.m.construct(c_.vec(c_.t_f, uint32_t(parts.size())), parts);
}

void Translator::image_offset(const TextureFetch& t, const Texture& x, uint32_t& flags, Module::Words& words) {
    const Shape& s = shape(x);
    if (s.cube || ((t.offset[0] | t.offset[1] | t.offset[2]) & 1)) return;      // a cube has none; place() has added those with halves
    Module::Words parts;
    bool any = false;
    for (uint32_t n = 0; n < s.spatial; ++n) {
        any = any || t.offset[n];
        parts.push_back(c_.i(t.offset[n] / 2));
    }
    if (!any) return;
    flags |= IoConstOffset;
    words.push_back(parts.size() == 1 ? parts[0] : c_.m.constant(OpConstantComposite, c_.vec(c_.t_i, uint32_t(parts.size())), parts));
}

Four Translator::apart(Id vector, const Texture& x) {
    Four v{};
    const Id scalar = x.number == 0 ? c_.t_f : x.number == 1 ? c_.t_u : c_.t_i;
    for (uint32_t n = 0; n < 4; ++n) {
        const Id one = c_.m.extract(scalar, vector, n);
        v[n] = x.number == 0 ? c_.f_bits(one) : x.number == 1 ? one : c_.i_bits(one);
    }
    return v;
}

void Translator::write_result(uint32_t target, bool relative, const std::array<uint8_t, 4>& select, const Four& bits, bool integer_one) {
    for (uint32_t n = 0; n < 4; ++n) {
        if (select[n] > 5) continue;                       // 7: the register keeps what it has
        write_maybe(target, relative, n, select[n] < 4 ? bits[select[n]] : select[n] == 4 ? c_.u(0) : c_.u(integer_one ? 1 : 0x3F800000));
    }
}

void Translator::texture_instruction(const TextureFetch& t) {
    if (t.other_constants) stop("%s reads the textures of another stage (ALT_CONST)", texture_name(t.op));
    switch (t.op) {
        case tex::LD: load_texel(t); return;
        case tex::GET_TEXTURE_RESINFO: case tex::GET_NUMBER_OF_SAMPLES: size_query(t); return;
        case tex::GET_COMP_TEX_LOD: level_query(t); return;
        case tex::GET_GRADIENTS_H: case tex::GET_GRADIENTS_V: case tex::KEEP_GRADIENTS: case tex::SET_GRADIENTS_H: case tex::SET_GRADIENTS_V: gradients(t); return;
        case tex::FETCH4: gather(t); return;
        case tex::MEM: case tex::GET_LERP: case tex::PASS: case tex::SET_CUBEMAP_INDEX: stop("%s is not translated", texture_name(t.op));
        default: sample(t); return;
    }
}

// SAMPLE and its variants: the level is computed (from the neighbours, in a pixel program only), given (L), computed with an addition (LB) or 0 (LZ); the gradients are the
// neighbours' or those that were set (G); the texel is compared with a reference (C).
void Translator::sample(const TextureFetch& t) {
    const uint32_t variant = (t.op - tex::SAMPLE) & 3;
    const bool own_gradients = (t.op - tex::SAMPLE) & 4, compares = (t.op - tex::SAMPLE) & 8;
    const Texture& x = texture(t.resource);
    const Shape& s = shape(x);
    if (s.samples) stop("%s of a texture with several samples", texture_name(t.op));
    if (compares && x.number) stop("%s of a texture of integers", texture_name(t.op));
    const Four from = numbers(coordinates(t));
    const bool w_is_level = variant == 1 || variant == 2;
    if (compares && w_is_level && s.coordinates > 2) stop("%s of a texture whose coordinates take the place of the reference", texture_name(t.op));
    const Id reference = compares ? from[w_is_level ? 2 : 3] : 0, at = place(t, x, from, true);
    const Id field = t.bias ? c_.f(float(t.bias) / 16.0f) : 0;                         // LOD_BIAS of the instruction

    uint32_t flags = 0;
    Module::Words words;
    bool exact = false;                                                               // a form of the image instruction with an explicit level
    const auto with_field = [&](Id v) { return field ? c_.op_f(OpFAdd, v, field) : v; };
    if (own_gradients && (variant == 0 || variant == 2)) {
        exact = true;
        flags |= IoGrad;
        const uint32_t count = s.cube ? 3 : s.spatial;
        // A bias makes the footprint larger by that power of 2.
        const Id bias = variant == 2 ? with_field(from[3]) : field, scale = bias ? c_.glsl_f(GExp2, {bias}) : 0;
        for (auto& direction : gradients_) {
            Module::Words parts;
            for (uint32_t n = 0; n < count; ++n) { const Id g = c_.load(direction[n]); parts.push_back(scale ? c_.op_f(OpFMul, g, scale) : g); }
            words.push_back(count == 1 ? parts[0] : c_.m.construct(c_.vec(c_.t_f, count), parts));
        }
    } else if (is_pixel() && (variant == 0 || variant == 2)) {
        const Id bias = variant == 2 ? with_field(from[3]) : field;
        if (bias) { flags |= IoBias; words.push_back(bias); }
    } else {                                                                          // without neighbours the computed level is 0
        exact = true;
        flags |= IoLod;
        words.push_back(variant == 3 ? c_.f(0) : with_field(variant == 0 ? c_.f(0) : from[3]));
    }
    image_offset(t, x, flags, words);

    const Id scalar = x.number == 0 ? c_.t_f : x.number == 1 ? c_.t_u : c_.t_i;
    Module::Words operands{sampled(x, t.sampler, compares), at};
    if (compares) operands.push_back(reference);
    if (flags) { operands.push_back(flags); operands.insert(operands.end(), words.begin(), words.end()); }
    Four result{};
    if (compares) {
        const Id v = c_.f_bits(c_.m.op_id(exact ? OpImageSampleDrefExplicitLod : OpImageSampleDrefImplicitLod, c_.t_f, operands));
        result = {v, v, v, v};
    } else {
        result = apart(c_.m.op_id(exact ? OpImageSampleExplicitLod : OpImageSampleImplicitLod, c_.vec(scalar, 4), operands), x);
    }
    write_result(t.target, t.target_relative, t.select, result, false);
}

// One component, the first, of four texels. The console gives them as (1, 0), (0, 1), (1, 1), (0, 0) counted from the corner; a graphics card as (0, 1), (1, 1), (1, 0), (0, 0).
void Translator::gather(const TextureFetch& t) {
    const Texture& x = texture(t.resource);
    const Shape& s = shape(x);
    if (s.samples || s.spatial != 2) stop("FETCH4 of a texture that has no four neighbours");
    const Id at = place(t, x, numbers(coordinates(t)), true), scalar = x.number == 0 ? c_.t_f : x.number == 1 ? c_.t_u : c_.t_i;
    uint32_t flags = 0;
    Module::Words words, operands{sampled(x, t.sampler, false), at, c_.u(0)};
    image_offset(t, x, flags, words);
    if (flags) { operands.push_back(flags); operands.insert(operands.end(), words.begin(), words.end()); }
    const Four texels = apart(c_.m.op_id(OpImageGather, c_.vec(scalar, 4), operands), x);
    write_result(t.target, t.target_relative, t.select, {texels[2], texels[0], texels[1], texels[3]}, false);
}

// One texel by its place: whole numbers, with the level or the sample last.
void Translator::load_texel(const TextureFetch& t) {
    const Texture& x = texture(t.resource);
    const Shape& s = shape(x);
    if (s.cube) stop("LD of a cube texture");
    const Four from = coordinates(t);
    Module::Words parts;
    for (uint32_t n = 0; n < s.coordinates; ++n) {
        Id v = c_.as_i(from[n]);
        if (n < s.spatial && t.offset[n]) v = c_.op_i(OpIAdd, v, c_.i(t.offset[n] >> 1));
        parts.push_back(v);
    }
    const Id at = parts.size() == 1 ? parts[0] : c_.m.construct(c_.vec(c_.t_i, uint32_t(parts.size())), parts), scalar = x.number == 0 ? c_.t_f : x.number == 1 ? c_.t_u : c_.t_i;
    const Id texel = c_.m.op_id(OpImageFetch, c_.vec(scalar, 4), {image(x), at, s.samples ? uint32_t(IoSample) : uint32_t(IoLod), c_.as_i(from[3])});
    write_result(t.target, t.target_relative, t.select, apart(texel, x), false);
}

}  // namespace nue::legacy::wiiu::latte::translation
