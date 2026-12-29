// The vertex shader of one key, while it is written. vertex.cpp has its inputs, outputs and the position, vertex_light.cpp the colours, vertex_texgen.cpp the coordinates.
#pragma once
#include "nue_legacy/dol/gfx/shader.hpp"
#include "shaders/code.hpp"
#include "shaders/fields.hpp"

#include <array>
#include <map>

namespace nue::legacy::dol::gx::shaders {

class VertexShader {
public:
    explicit VertexShader(const VertexKey& key);
    d3d11x::TranslatedShader make();

private:
    enum Member : uint32_t { kProjection, kViewport, kPositionMatrices, kNormalMatrices, kPostMatrices, kLights, kAmbient, kMaterial };
    enum LightRow : uint32_t { kColor, kCosine, kDistance, kPosition, kDirection };                  // of the five vectors of a light
    using Color = std::array<Id, 4>;
    using Coordinate = std::array<Id, 3>;                           // s, t, q

    // ---- vertex.cpp
    enum Input : uint32_t { kInPosition, kInMatrices, kInMatricesMore, kInNormal, kInBinormal, kInTangent, kInColor0, kInTexture0 = 8 };
    Id attribute(uint32_t location);                                // its value; the first use says that the shader reads it
    Id matrix_index(uint32_t which);                                // 0 the position's, 1-8 those of the coordinates: a row, 0 to 63
    Id row(Member matrices, Id first, uint32_t n);                  // row first + n of a matrix memory; the memory begins again after its end
    Id with(Id v3, float w);                                        // a vec3 with a fourth number
    Id xyz(Id v4);
    Id transformed(Id direction);                                   // by the normal matrix
    Id normalized(Id v3, Id otherwise = 0);                         // a vector without a length gives `otherwise`, or zeros
    void write_position();

    // ---- vertex_light.cpp
    Color lit(uint32_t channel, bool color, bool alpha);            // 0 to 255; only the parts that are asked for
    Id vertex_color(uint32_t channel, uint32_t component);
    Id light(uint32_t n, uint32_t attenuation, uint32_t diffuse);   // how much of it falls on the vertex
    Id quotient(Id a, Id b);

    // ---- vertex_texgen.cpp
    Coordinate coordinate(uint32_t n);
    Coordinate by_matrix(uint32_t n, const Texgen& t);
    Coordinate emboss(const Texgen& t);
    Id source(const Texgen& t);

    const VertexKey& key_;
    Code c_;
    d3d11x::TranslatedShader out_;
    std::array<Id, 16> attributes_{};
    Id view_ = 0;                                                   // the position before the projection: (x, y, z, 1)
    Id view3_ = 0;
    Id normal_ = 0;                                                 // transformed, of length 1
    std::array<Color, 2> colors_{};
    std::array<Coordinate, 8> coordinates_{};
    std::map<uint32_t, Id> lights_;
};

}  // namespace nue::legacy::dol::gx::shaders
