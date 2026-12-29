// Texture coordinates: those of the vertex, or generated component by component from where it is and where it faces; then a matrix per stage.
#include "vertex/arithmetic.hpp"
#include "vertex/fixed.hpp"
#include "vertex/layout.hpp"

namespace nue::legacy::xbox::gfx::vtx {

// The way from the eye to the vertex, thrown back by the surface. For an infinitely far viewer the way is the same everywhere.
Val FixedWriter::reflected() {
    if (!reflected_) {
        const Val n = normal();
        const Val way = flags.infinite_viewer ? join({c.number(0), c.number(0), c.number(1)}) : unit(pick(eye_position(), {0, 1, 2}));
        reflected_ = way - n * (dot(way, n) * 2.0f);
    }
    return *reflected_;
}

Val FixedWriter::texture(uint32_t stage) {
    const uint32_t planes = kConstantTexGen + 8 * stage;
    const Val given = c.attribute(9 + stage);
    Four t;
    for (uint32_t n = 0; n < 4; ++n) {
        switch (flags.texgen[stage][n]) {
            case TexGen::Off: t[n] = given[n]; break;
            case TexGen::EyeLinear: t[n] = dot(c.row(planes + n), eye_position()); break;
            case TexGen::ObjectLinear: t[n] = dot(c.row(planes + n), c.attribute(0)); break;
            case TexGen::Normal: t[n] = normal()[n]; break;
            case TexGen::Reflection: t[n] = reflected()[n]; break;
            case TexGen::Sphere: {
                // The square of the length of r + (0, 0, 1).
                const Val r = reflected(), z = r[2] + 1.0f, square = r[0] * r[0] + r[1] * r[1] + z * z;
                t[n] = times(r[n], reciprocal_root(square)) * 0.5f + 0.5f;
                break;
            }
        }
    }
    return flags.texture_matrix[stage] ? transform(planes + 4, join(t), 4) : join(t);
}

}  // namespace nue::legacy::xbox::gfx::vtx
