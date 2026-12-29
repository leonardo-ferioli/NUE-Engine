// The fixed function: transform, skinning, lighting, texture coordinate generation, fog and point size, from the matrices and vectors in the constants.
#pragma once
#include "vertex/finish.hpp"

#include <optional>

namespace nue::legacy::xbox::gfx::vtx {

nue::d3d11x::TranslatedShader fixed_shader(const Flags& flags);

// The parts share what the vertex is in eye space. Each value is written when the first of them asks for it.
class FixedWriter {
public:
    FixedWriter(Code& code, const Flags& flags) : c(code), flags(flags) {}

    Val transform(uint32_t row, Val v, uint32_t size);              // each component is the product of `v` with one of the rows from `row` on
    Val eye_position();                                             // x, y, z, w, by the weighted matrices
    Val eye_point();                                                // divided by w
    Val normal();

    void light(Results& r);                                         // fixed_lights.cpp
    Val texture(uint32_t stage);                                    // fixed_texgen.cpp

    Code& c;
    const Flags& flags;

private:
    Val skinned(uint32_t first_row, Val v, uint32_t size);
    Val reflected();
    std::optional<Val> eye_, point_, normal_, reflected_;
};

}  // namespace nue::legacy::xbox::gfx::vtx
