#include "vertex/primitives.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

using nue::d3d11x::Topology;

// The vertices of a batch by their place in it.
struct Order {
    const std::vector<uint32_t>& given;
    uint32_t operator[](uint32_t n) const { return given.empty() ? n : given[n]; }
};

struct Lists {
    Order at;
    std::vector<uint32_t> out;
    void line(uint32_t a, uint32_t b) { out.push_back(at[a]); out.push_back(at[b]); }
    void triangle(uint32_t a, uint32_t b, uint32_t c) { out.push_back(at[a]); out.push_back(at[b]); out.push_back(at[c]); }
};

uint32_t least_vertices(Primitive p) {
    switch (p) {
        case Primitive::Points: return 1;
        case Primitive::Lines: case Primitive::LineLoop: case Primitive::LineStrip: return 2;
        case Primitive::Quads: case Primitive::QuadStrip: return 4;
        default: return 3;
    }
}

// Segments with the vertex that gives the colour in front.
void flat_lines(Primitive p, bool first, uint32_t count, Lists& l) {
    const auto segment = [&](uint32_t a, uint32_t b) { if (first) l.line(a, b); else l.line(b, a); };
    for (uint32_t n = 0; n + 1 < count; n += p == Primitive::Lines ? 2 : 1) segment(n, n + 1);
    if (p == Primitive::LineLoop) segment(count - 1, 0);
}

// Triangles turned, not mirrored, until that vertex is in front. In a strip and in a fan the first one is the older of the two that move on; the fan's hub never gives it.
void flat_triangles(Primitive p, bool first, uint32_t count, Lists& l) {
    if (p == Primitive::Triangles) {
        for (uint32_t n = 0; n + 2 < count; n += 3) { if (first) l.triangle(n, n + 1, n + 2); else l.triangle(n + 2, n, n + 1); }
    } else if (p == Primitive::TriangleStrip) {
        for (uint32_t n = 0; n + 2 < count; ++n) {
            const uint32_t b = n + 1 + (n & 1), c = n + 2 - (n & 1);                // every second triangle goes round the other way
            if (first) l.triangle(n, b, c);
            else if (n & 1) l.triangle(b, c, n);
            else l.triangle(c, n, b);
        }
    } else {
        for (uint32_t n = 1; n + 1 < count; ++n) { if (first) l.triangle(n, n + 1, 0); else l.triangle(n + 1, 0, n); }
    }
}

void quads(Primitive p, bool flat, uint32_t count, Lists& l) {
    const uint32_t step = p == Primitive::Quads ? 4 : 2;
    for (uint32_t n = 0; n + 3 < count; n += step) {
        // The corners in order around the quad.
        const uint32_t a = n, b = n + 1, c = p == Primitive::Quads ? n + 2 : n + 3, d = p == Primitive::Quads ? n + 3 : n + 2, last = n + 3;
        if (!flat) {
            if (p == Primitive::Quads) { l.triangle(a, b, c); l.triangle(a, c, d); }
            else { l.triangle(a, b, d); l.triangle(d, b, c); }
        } else if (last == d) {                                     // the last vertex gives the colour whatever the setting says, so both halves need it
            l.triangle(d, a, b); l.triangle(d, b, c);
        } else {
            l.triangle(c, d, a); l.triangle(c, a, b);
        }
    }
}

}  // namespace

Shading shading_of(const KelvinState& state) {
    if (state.get(kShadeMode) != 0x1D00) return Shading::Smooth;
    return state.get(kProvokingVertex) == 1 ? Shading::FlatFirst : Shading::FlatLast;
}

bool assemble(Primitive p, Shading shading, uint32_t count, std::vector<uint32_t>& indices, Topology& topology) {
    if (count < least_vertices(p)) return false;
    const bool flat = shading != Shading::Smooth, first = shading == Shading::FlatFirst;
    Lists l{{indices}, {}};
    switch (p) {
        case Primitive::Points: topology = Topology::PointList; return true;
        case Primitive::Lines:
            topology = Topology::LineList;
            if (shading != Shading::FlatLast) return true;
            flat_lines(p, first, count, l);
            break;
        case Primitive::LineStrip: case Primitive::LineLoop:
            if (shading == Shading::FlatLast) {
                topology = Topology::LineList;
                flat_lines(p, first, count, l);
                break;
            }
            topology = Topology::LineStrip;
            if (p == Primitive::LineStrip) return true;
            for (uint32_t n = 0; n < count; ++n) l.out.push_back(l.at[n]);
            l.out.push_back(l.at[0]);
            break;
        case Primitive::Triangles:
            topology = Topology::TriangleList;
            if (shading != Shading::FlatLast) return true;
            flat_triangles(p, first, count, l);
            break;
        case Primitive::TriangleStrip:
            topology = flat ? Topology::TriangleList : Topology::TriangleStrip;
            if (!flat) return true;
            flat_triangles(p, first, count, l);
            break;
        case Primitive::TriangleFan:
            topology = Topology::TriangleList;
            if (flat) flat_triangles(p, first, count, l);
            else for (uint32_t n = 1; n + 1 < count; ++n) l.triangle(0, n, n + 1);
            break;
        case Primitive::Polygon:                                    // its first vertex gives the colour, always
            topology = Topology::TriangleList;
            for (uint32_t n = 1; n + 1 < count; ++n) l.triangle(0, n, n + 1);
            break;
        case Primitive::Quads: case Primitive::QuadStrip:
            topology = Topology::TriangleList;
            quads(p, flat, count, l);
            break;
    }
    indices = std::move(l.out);
    return true;
}

}  // namespace nue::legacy::xbox::gfx::vtx
