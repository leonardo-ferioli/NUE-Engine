// Vertices of the stream -> vertices of the host. Indexed attributes are read from the game's memory now: the game may change it after the draw.
#pragma once
#include "nue_legacy/dol/gfx/stream.hpp"

#include <vector>

namespace nue::legacy::dol::gx {

struct Vertex {                                 // one layout for every draw: shaders are fewer that way
    float position[3];
    uint32_t matrices;                          // position matrix, then texture matrices 0-2, one byte each: rows in the matrix memory
    uint32_t matrices_more[2];                  // texture matrices 3-6, then 7
    float normal[3], binormal[3], tangent[3];
    uint8_t color[2][4];                        // r, g, b, a
    float texture[8][2];
};
struct Geometry { std::vector<Vertex> vertices; std::vector<uint32_t> indices; bool lines = false, points = false; };        // triangles, unless it says otherwise

// Appends the draw. Quads, fans and strips become lists; lines and points stay what they are (their width is the shader's or the renderer's business).
void decode(const State& state, Memory& memory, const Draw& draw, Geometry& out);

}  // namespace nue::legacy::dol::gx
