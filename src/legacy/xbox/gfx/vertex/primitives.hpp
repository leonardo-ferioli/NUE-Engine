// The ten primitives of the chip as the lists and strips of a modern renderer.
#pragma once
#include "kelvin/state.hpp"

#include "nue_legacy/d3d11x/types.hpp"

namespace nue::legacy::xbox::gfx::vtx {

// Whose colour a flat primitive has. Renderers take the first vertex of each line or triangle.
enum class Shading { Smooth, FlatFirst, FlatLast };
Shading shading_of(const KelvinState& state);

// `indices` name the vertices of the batch in order; none: 0 to count - 1. It is replaced by the primitives' indices, or left empty when the order is that of the vertices.
// False: too few vertices for one primitive.
bool assemble(Primitive primitive, Shading shading, uint32_t count, std::vector<uint32_t>& indices, nue::d3d11x::Topology& topology);

}  // namespace nue::legacy::xbox::gfx::vtx
