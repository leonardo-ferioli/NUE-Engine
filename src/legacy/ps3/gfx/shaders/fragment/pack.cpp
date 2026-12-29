// Several small numbers in the 32 bits of one component, and out of them again. The first number lies in the lowest bits.
#include "shaders/fragment/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

Id Translator::pack(const Instruction& in) {
    Id v = source(in, 0);
    if (in.op == Op::PK2) {
        v = to_half(w_, v);
        return w_.ext(GPackHalf2x16, w_.t_uint(), {w_.first(v, 2)});
    }
    if (in.op == Op::PKG) {
        const Id rgb = encode_srgb(w_, w_.first(v, 3));
        v = w_.join(w_.extract(w_.t_float(), rgb, 0), w_.extract(w_.t_float(), rgb, 1), w_.extract(w_.t_float(), rgb, 2), w_.part(v, 3));
    }
    // PK4: signed numbers from -128/127 to 1, with 128 added: byte 128 is 0.
    const bool sign = in.op == Op::PK4;
    const uint32_t count = in.op == Op::PK16 ? 2 : 4, width = 32 / count;
    const float low = sign ? -128.0f / 127 : 0.0f, most = sign ? 127.0f : float((1u << width) - 1);
    v = w_.ext(GNClamp, w_.floats(), {v, w_.number(low), w_.number(1)});
    v = w_.multiply(v, w_.number(most));
    if (sign) v = w_.add(v, w_.number(128));
    const Id whole = w_.pure(OpConvertFToU, w_.uints(), {w_.ext(GRoundEven, w_.floats(), {v})});
    Id word = w_.extract(w_.t_uint(), whole, 0);
    for (uint32_t i = 1; i < count; ++i) {
        const Id moved = w_.pure(OpShiftLeftLogical, w_.t_uint(), {w_.extract(w_.t_uint(), whole, i), w_.u32(i * width)});
        word = w_.pure(OpBitwiseOr, w_.t_uint(), {word, moved});
    }
    return word;
}

Id Translator::unpack(const Instruction& in) {
    const Id word = source_bits(in, 0);
    if (in.op == Op::UP2) {
        const Id pair = w_.ext(GUnpackHalf2x16, w_.floats(2), {word});
        return w_.shuffle(w_.floats(), pair, pair, 2, {0, 1, 0, 1});
    }
    const bool wide = in.op == Op::UP16;
    const Id words = w_.construct(w_.uints(), {word, word, word, word});
    const Id places = wide ? w_.constant(OpConstantComposite, w_.uints(), {w_.u32(0), w_.u32(16), w_.u32(0), w_.u32(16)})
                           : w_.constant(OpConstantComposite, w_.uints(), {w_.u32(0), w_.u32(8), w_.u32(16), w_.u32(24)});
    const Id fields = w_.pure(OpBitwiseAnd, w_.uints(), {w_.pure(OpShiftRightLogical, w_.uints(), {words, places}), w_.word(wide ? 0xFFFF : 0xFF)});
    const Id v = w_.pure(OpConvertUToF, w_.floats(), {fields});
    if (in.op == Op::UP4) return w_.divide(w_.subtract(v, w_.number(128)), w_.number(127));
    const Id part = w_.divide(v, w_.number(wide ? 65535.0f : 255.0f));
    if (in.op != Op::UPG) return part;
    return w_.merge(part, decode_srgb(w_, part, 4), 7);
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
