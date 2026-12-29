// The two colour channels: material times light, where light is an ambient colour and up to eight lights. The console adds whole numbers of 8 bits a light and
// multiplies by the sum as (material * (sum + sum / 128)) / 256; between them, the shares of a light are real numbers.
#include "shaders/vertex.hpp"

namespace nue::legacy::dol::gx::shaders {
using namespace spirv;

Id VertexShader::vertex_color(uint32_t channel, uint32_t component) {
    const uint32_t first = kHasColor0, second = kHasColor1;
    const bool has_first = key_.attributes & first, has_second = key_.attributes & second;
    if (channel ? !(has_first && has_second) : !(has_first || has_second)) return c_.number(255);    // a colour that the vertices do not have is white
    const Id value = attribute(kInColor0 + (channel || !has_first ? 1 : 0));                         // the second one alone counts as the first
    return c_.is_byte(c_.rounded(c_.fmul(c_.part(value, component), c_.real(255))));
}

// a / b, and what the console answers for b = 0
Id VertexShader::quotient(Id a, Id b) {
    const Id zero = c_.real(0), one = c_.real(1), none = c_.fequal(b, zero);
    return c_.select_real(none, c_.select_real(c_.fgreater(a, zero), one, zero), c_.fdiv(a, c_.select_real(none, one, b)));
}

Id VertexShader::light(uint32_t n, uint32_t attenuation, uint32_t diffuse) {
    Id& share = lights_[n | attenuation << 3 | diffuse << 5];
    if (share) return share;
    if (!normal_) normal_ = normalized(transformed(attribute(kInNormal)));
    const auto of_light = [&](LightRow r) { return c_.uniform(kLights, 5 * n + r); };
    const auto polynomial = [&](Id factors, Id x, Id square) {      // (1, x, x^2) . factors
        return c_.fadd(c_.fadd(c_.part(factors, 0), c_.fmul(c_.part(factors, 1), x)), c_.fmul(c_.part(factors, 2), square));
    };
    const Id zero = c_.real(0);
    const Id to_light = c_.m.pure(OpFSub, c_.t_real(3), {xyz(of_light(kPosition)), view3_});
    Id direction, reach;                                            // reach: the attenuation
    if (attenuation == 3) {                                         // spot: by the angle to the light's axis, and by the distance
        const Id square = c_.dot(to_light, to_light), distance = c_.ext(GSqrt, c_.t_real(), {square});
        direction = normalized(to_light);
        const Id angle = c_.fmax(zero, c_.dot(direction, xyz(of_light(kDirection))));
        reach = quotient(c_.fmax(zero, polynomial(of_light(kCosine), angle, c_.fmul(angle, angle))), polynomial(of_light(kDistance), distance, square));
    } else if (attenuation == 1) {                                  // specular: the light's direction is the half vector, both polynomials take its angle to the normal
        direction = normalized(to_light);
        const Id lit = c_.fmax(zero, c_.dot(normal_, xyz(of_light(kDirection))));
        const Id angle = c_.select_real(c_.fgreater(zero, c_.dot(normal_, direction)), zero, lit), square = c_.fmul(angle, angle);
        const Id distance = diffuse ? normalized(xyz(of_light(kDistance))) : of_light(kDistance);
        reach = quotient(c_.fmax(zero, polynomial(of_light(kCosine), angle, square)), polynomial(distance, angle, square));
    } else {
        direction = normalized(to_light, normal_);
        reach = c_.real(1);
    }
    if (diffuse == 0) return share = reach;
    Id slope = c_.dot(direction, normal_);
    if (diffuse == 2) slope = c_.fmax(zero, slope);
    return share = attenuation == 1 || attenuation == 3 ? c_.fmul(reach, slope) : slope;
}

VertexShader::Color VertexShader::lit(uint32_t channel, bool color, bool alpha) {
    Color out{};
    for (uint32_t c = color ? 0 : 3; c < (alpha ? 4u : 3u); ++c) {
        const Channel l = shaders::channel(key_.channel[channel + (c == 3 ? 2 : 0)]);
        const Id material = l.vertex_material ? vertex_color(channel, c) : c_.is_byte(c_.to_whole(c_.part(c_.uniform(kMaterial, channel), c)));
        if (!l.lit) {
            out[c] = material;
            continue;
        }
        Id sum = l.vertex_ambient ? vertex_color(channel, c) : c_.is_byte(c_.to_whole(c_.part(c_.uniform(kAmbient, channel), c)));
        for (uint32_t n = 0; n < 8; ++n) {
            if (!(l.lights >> n & 1)) continue;
            const Id amount = c_.fmul(light(n, l.attenuation, l.diffuse), c_.part(c_.uniform(kLights, 5 * n + kColor), c));
            // Eight of these limits still fit a whole number; one light of that size is white or black already
            sum = c_.add(sum, c_.rounded(c_.fclamp(amount, -16777216.0f, 16777216.0f)));
        }
        sum = c_.clamp(sum, 0, 255);
        out[c] = c_.is_byte(c_.shr(c_.mul(material, c_.add(sum, c_.shr(sum, 7))), 8));
    }
    return out;
}

}  // namespace nue::legacy::dol::gx::shaders
