// Texture lookups, and what the console's texture units do to a texel that no sampler of the host does.
#include "shaders/fragment/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

Id Translator::lookup(const Instruction& in) {
    static constexpr uint32_t kCoordinates[4] = {2, 1, 3, 3};
    const uint32_t unit = in.texture, kind = key_.textures[unit], n = kCoordinates[kind & 3];
    Id at = source(in, 0);
    if (in.op == Op::TEXBEM || in.op == Op::TXPBEM) {                     // the coordinate moved as BEM does it
        const Id b = source(in, 1), c = source(in, 2);
        const Id moved = w_.add(w_.multiply(w_.swizzle(b, {0, 0, 0, 0}), w_.swizzle(c, {0, 2, 0, 2})), w_.multiply(w_.swizzle(b, {1, 1, 1, 1}), w_.swizzle(c, {1, 3, 1, 3})));
        at = w_.merge(at, w_.add(at, moved), 3);
    }
    if (in.op == Op::TXP || in.op == Op::TXPBEM) at = w_.merge(at, w_.divide(at, w_.swizzle(at, {3, 3, 3, 3})), 7);
    const Id scale = kind & kTextureTexels ? w_.from_bits(w_.first_words(resources_.uniform(Units, w_.u32(unit)), n), n) : 0;
    const auto place = [&](Id v) { return scale ? w_.multiply(w_.first(v, n), scale, n) : w_.first(v, n); };

    uint32_t operands = 0;
    Module::Words arguments;
    switch (in.op) {
        case Op::TXB: operands = IoBias; arguments = {w_.part(source(in, 1), 0)}; break;
        case Op::TXL: operands = IoLod; arguments = {w_.part(source(in, 1), 0)}; break;
        case Op::TXD: operands = IoGrad; arguments = {place(source(in, 1)), place(source(in, 2))}; break;
        default: break;
    }
    const Id coordinate = place(at);
    if (kind & kTextureCompare) {
        if ((kind & 3) == kTexture3D) fail("a depth comparison in a texture of three dimensions, unit " + std::to_string(unit));
        const Id reference = saturate(w_, w_.part(at, (kind & 3) == kTextureCube ? 3 : 2), 1);
        const bool given = operands & (IoLod | IoGrad);
        return w_.spread(resources_.texel(unit, kind, given ? OpImageSampleDrefExplicitLod : OpImageSampleDrefImplicitLod, coordinate, reference, operands, arguments));
    }
    const bool given = operands & (IoLod | IoGrad);
    return finish_texel(unit, kind, resources_.texel(unit, kind, given ? OpImageSampleExplicitLod : OpImageSampleImplicitLod, coordinate, 0, operands, arguments));
}

Id Translator::finish_texel(uint32_t unit, uint32_t kind, Id texel) {
    if (kind & kTextureDepthBytes) texel = depth_bytes(w_.part(texel, 0));
    if (kind & (kTextureRemap | kTextureConvert)) {
        const Id control = w_.extract(w_.t_uint(), resources_.uniform(Units, w_.u32(unit)), 3);
        if (kind & kTextureRemap) texel = remap(control, texel);
        if (kind & kTextureConvert) texel = convert(control, texel);
    }
    if (kind & kTextureAlphaKill) kill(w_.compare(OpFOrdEqual, w_.part(texel, 3), w_.f32(0), 1));
    return texel;
}

// Games read a depth buffer as if it were a picture with four bytes for each pixel, and put the depth together again in the program: 24 bits, the highest eight in alpha.
Id Translator::depth_bytes(Id depth) {
    const Id scaled = w_.multiply(saturate(w_, depth, 1), w_.f32(16777215), 1);
    const Id whole = w_.pure(OpConvertFToU, w_.t_uint(), {w_.ext(GRoundEven, w_.t_float(), {scaled})});
    const Id words = w_.construct(w_.uints(), {whole, whole, whole, whole});
    const Id places = w_.constant(OpConstantComposite, w_.uints(), {w_.u32(8), w_.u32(0), w_.u32(0), w_.u32(16)});
    const Id bytes = w_.pure(OpBitwiseAnd, w_.uints(), {w_.pure(OpShiftRightLogical, w_.uints(), {words, places}), w_.word(255)});
    return w_.merge(w_.number(0), w_.divide(w_.pure(OpConvertUToF, w_.floats(), {bytes}), w_.number(255)), 11);       // the stencil is not there: 0
}

// Two bits for each of a, r, g, b say which of a, r, g, b it takes, and two more whether it is 0, 1 or that one.
Id Translator::remap(Id control, Id texel) {
    const Id by_code = w_.swizzle(texel, {3, 0, 1, 2});
    const auto two_bits = [&](uint32_t place) { return w_.pure(OpBitwiseAnd, w_.t_uint(), {w_.pure(OpShiftRightLogical, w_.t_uint(), {control, w_.u32(place)}), w_.u32(3)}); };
    std::array<Id, 4> parts{};
    for (uint32_t i = 0; i < 4; ++i) {
        const Id taken = w_.pure(OpVectorExtractDynamic, w_.t_float(), {by_code, two_bits(i * 2)}), mode = two_bits(8 + i * 2);
        const Id constant = w_.choose(w_.pure(OpIEqual, w_.t_bool(), {mode, w_.u32(1)}), w_.f32(1), w_.f32(0), 1);
        parts[i] = w_.choose(w_.pure(OpUGreaterThanEqual, w_.t_bool(), {mode, w_.u32(2)}), taken, constant, 1);
    }
    return w_.join(parts[1], parts[2], parts[3], parts[0]);
}

Id Translator::convert(Id control, Id texel) {
    const auto flags = [&](uint32_t low) {
        const Id bits = w_.constant(OpConstantComposite, w_.uints(), {w_.u32(1u << low), w_.u32(2u << low), w_.u32(4u << low), w_.u32(8u << low)});
        const Id all = w_.construct(w_.uints(), {control, control, control, control});
        return w_.pure(OpINotEqual, w_.bools(), {w_.pure(OpBitwiseAnd, w_.uints(), {all, bits}), w_.word(0)});
    };
    texel = w_.choose(flags(20), decode_srgb(w_, texel, 4), texel);
    return w_.choose(flags(24), w_.subtract(w_.multiply(texel, w_.number(2)), w_.number(1)), texel);
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
