#include "shaders/emit/maths.hpp"

#include <limits>

namespace nue::legacy::ps3::rsx::shaders {
using namespace spirv;

Id saturate(Writer& w, Id v, uint32_t n) { return w.ext(GNClamp, w.floats(n), {v, w.number(0, n), w.number(1, n)}); }

Id limit(Writer& w, Id v, float bound) {
    const Id inside = w.ext(GNClamp, w.floats(), {v, w.number(-bound), w.number(bound)});
    return w.choose(w.pure(OpIsNan, w.bools(), {v}), w.number(0), inside);
}

Id minimum(Writer& w, Id a, Id b, uint32_t n) { return w.ext(GNMin, w.floats(n), {a, b}); }
Id maximum(Writer& w, Id a, Id b, uint32_t n) { return w.ext(GNMax, w.floats(n), {a, b}); }

Id logarithm(Writer& w, Id x) {
    const Id size = w.absolute(x, 1);
    const Id result = w.choose(w.compare(OpFOrdEqual, size, w.f32(0), 1), w.f32(-std::numeric_limits<float>::infinity()), w.ext(GLog2, w.t_float(), {size}), 1);
    return w.choose(w.compare(OpFOrdLessThan, x, w.f32(0), 1), w.not_a_number(), result, 1);
}

Id reciprocal_root(Writer& w, Id x, bool finite) {
    Id size = w.absolute(x, 1);
    if (finite) size = maximum(w, size, w.f32(std::numeric_limits<float>::min()), 1);
    return w.divide(w.f32(1), w.ext(GSqrt, w.t_float(), {size}), 1);
}

Id power(Writer& w, Id base, Id exponent) {
    // The logarithm of 0 is kept finite, or 0 * infinity would make a NaN of 0^0.
    const Id log = maximum(w, logarithm(w, base), w.f32(std::numeric_limits<float>::lowest()), 1);
    return w.ext(GExp2, w.t_float(), {w.multiply(exponent, log, 1)});
}

Id lit(Writer& w, Id v) {
    constexpr float kMost = 128.0f - 1.0f / 256;
    const Id zero = w.f32(0), one = w.f32(1);
    const Id diffuse = maximum(w, w.part(v, 0), zero, 1), specular = maximum(w, w.part(v, 1), zero, 1);
    const Id exponent = w.ext(GNClamp, w.t_float(), {w.part(v, 3), w.f32(-kMost), w.f32(kMost)});
    const Id shine = w.choose(w.compare(OpFOrdGreaterThan, w.part(v, 0), zero, 1), power(w, specular, exponent), zero, 1);
    return w.join(one, diffuse, shine, one);
}

Id to_half(Writer& w, Id v) {
    const Id bits = w.bits_of(v);
    const Id cut = w.from_bits(w.pure(OpBitwiseAnd, w.uints(), {bits, w.word(0xFFFFE000)}));
    const Id infinite = w.from_bits(w.pure(OpBitwiseOr, w.uints(), {w.pure(OpBitwiseAnd, w.uints(), {bits, w.word(0x80000000)}), w.word(0x7F800000)}));
    return w.choose(w.compare(OpFOrdGreaterThanEqual, w.absolute(v), w.number(65536)), infinite, cut);
}

Id encode_srgb(Writer& w, Id rgb) {
    const Id c = saturate(w, rgb, 3);
    const Id curve = w.subtract(w.multiply(w.number(1.055f, 3), w.ext(GPow, w.floats(3), {c, w.number(1 / 2.4f, 3)}), 3), w.number(0.055f, 3), 3);
    return w.choose(w.compare(OpFOrdLessThan, c, w.number(0.0031308f, 3), 3), w.multiply(c, w.number(12.92f, 3), 3), curve, 3);
}

Id decode_srgb(Writer& w, Id v, uint32_t n) {
    const Id base = maximum(w, w.divide(w.add(v, w.number(0.055f, n), n), w.number(1.055f, n), n), w.number(0, n), n);
    const Id curve = w.ext(GPow, w.floats(n), {base, w.number(2.4f, n)});
    return w.choose(w.compare(OpFOrdLessThanEqual, v, w.number(0.04045f, n), n), w.divide(v, w.number(12.92f, n), n), curve, n);
}

}  // namespace nue::legacy::ps3::rsx::shaders
