// Vertex formats: words as the game wrote them -> bits of four components.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

// The processor writes big-endian numbers and the graphics processor reads little-endian ones: a fetch says how wide what it turns around is.
Four Translator::swapped(const Four& words, uint32_t endian) {
    const auto in_16 = [&](Id w) {
        const Id mask = c_.u(0x00FF00FF);
        return c_.op_u(OpBitwiseOr, c_.op_u(OpShiftLeftLogical, c_.op_u(OpBitwiseAnd, w, mask), c_.u(8)), c_.op_u(OpBitwiseAnd, c_.op_u(OpShiftRightLogical, w, c_.u(8)), mask));
    };
    const auto in_32 = [&](Id w) {
        const Id half = in_16(w);
        return c_.op_u(OpBitwiseOr, c_.op_u(OpShiftLeftLogical, half, c_.u(16)), c_.op_u(OpShiftRightLogical, half, c_.u(16)));
    };
    Four v = words;
    if (endian == 0) return v;
    for (Id& w : v) if (w) w = endian == 1 ? in_16(w) : in_32(w);
    if (endian == 3) { std::swap(v[0], v[1]); std::swap(v[2], v[3]); }
    return v;
}

Id Translator::unpack_field(uint32_t width, bool is_float, const Numbers& n, Id bits) {
    if (is_float) {
        if (width == 32) return bits;
        // 11 and 10 bits are the upper bits of a positive half float.
        const Id half = width == 16 ? bits : c_.op_u(OpShiftLeftLogical, bits, c_.u(15 - width));
        return c_.f_bits(c_.m.extract(c_.t_f, c_.m.ext(GUnpackHalf2x16, c_.vec(c_.t_f, 2), {half}), 0));
    }
    const Id whole = n.is_signed && width < 32 ? c_.i_bits(c_.field_i(bits, 0, width)) : bits;
    if (n.number == 1 || (width == 32 && n.number != 2)) return whole;                       // no format has normalised numbers of 32 bits
    const Id number = n.is_signed ? c_.op_f(OpConvertSToF, c_.as_i(whole)) : c_.op_f(OpConvertUToF, whole);
    if (n.number == 2) return c_.f_bits(number);
    const float all = float((1u << width) - 1), half = float((1u << (width - 1)) - 1);
    if (!n.is_signed) return c_.f_bits(c_.op_f(OpFDiv, number, c_.f(all)));
    if (n.no_zero) return c_.f_bits(c_.op_f(OpFDiv, c_.op_f(OpFAdd, c_.op_f(OpFMul, number, c_.f(2)), c_.f(1)), c_.f(all)));
    return c_.f_bits(c_.glsl_f(GFMax, {c_.op_f(OpFDiv, number, c_.f(half)), c_.f(-1)}));     // the lowest number would be a little less than -1
}

// What a format does not have is 0, and 1 for the fourth.
Four Translator::unpack(const VertexFormat& format, const Numbers& n, const Four& words) {
    Four v{c_.u(0), c_.u(0), c_.u(0), c_.u(n.number == 1 && !format.is_float ? 1 : 0x3F800000)};
    for (uint32_t k = 0; k < format.components; ++k) {
        const VertexFormat::Field& f = format.fields[k];
        const Id word = words[f.word] ? words[f.word] : c_.u(0);
        v[k] = unpack_field(f.width, format.is_float, n, f.width == 32 ? word : c_.field_u(word, f.at, f.width));
    }
    return v;
}

}  // namespace nue::legacy::wiiu::latte::translation
