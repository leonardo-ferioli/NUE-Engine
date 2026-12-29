// Where a draw lands: viewport and scissor as the vertex stage and bgfx want them, and the few things that have to be known about the vertices before a graphics card gets them. No graphics card needed.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <span>
#include <vector>

namespace nue::legacy::raster::gpu {

// What a renderer thinks of clip space and of a target's rows.
struct ClipSpace {
    bool depth_from_minus_one = false;                         // z goes from -w to w (OpenGL), not from 0 to w
    bool upside_down = false;                                  // the first row in memory is the lowest one (OpenGL, when it draws to a texture): y is mirrored, and the memory has the top row first as everywhere
};

struct Placement {
    Float4 vectors[2];                                         // for the vertex stage (spirv/bindings.hpp)
    Rect area;                                                 // the pixels that can change, y from the top
    Rect scissor;                                              // the same in the renderer's rows
    bool empty = false;
};
// `viewport` and `scissor` as in DrawDesc, on a target of width x height. The renderer's own viewport is always the whole target.
Placement place(const Rect& viewport, const Rect& scissor, uint32_t width, uint32_t height, const ClipSpace& clip, float bias);

// The smallest rectangle inside `area` that holds everything the vertices can touch. All of `area` when one of them is not in front of the eye.
Rect touched(std::span<const Vertex> vertices, const Rect& viewport, const Rect& area);

// Whether each vertex is between the clip planes of depth, with the bias and without it: then the vertex stage may add it, and nothing is cut away that should not be.
bool bias_fits(std::span<const Vertex> vertices, float bias);

// The vertices or indices that make whole primitives of vertices that exist and are finite. Fine draws are left as they are; for others `kept` gets indices. `beyond` says that an index was too large.
struct Primitives {
    std::span<const uint32_t> indices;                         // empty: the first `count` vertices in order
    uint32_t count = 0;
    bool beyond = false;
};
Primitives usable(Topology topology, std::span<const Vertex> vertices, std::span<const uint32_t> indices, std::vector<uint32_t>& kept);

// The largest rectangle with this shape (width / height) in the middle of a window.
Rect letterbox(uint32_t width, uint32_t height, float aspect);

// Puts each point on the centre of the pixel that holds it. Graphics cards agree on which pixel that is only for the centre.
void centre_points(Vertex* vertices, size_t count, const Rect& viewport);

}  // namespace nue::legacy::raster::gpu
