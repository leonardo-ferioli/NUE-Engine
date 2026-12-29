// The ten primitives as lists and strips: which vertices, in which direction, and whose colour a flat one has.
#include "nue_test.h"

#include "vertex/primitives.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

using namespace nue::legacy::xbox::gfx;
using nue::d3d11x::Topology;
using vtx::Shading;
using List = std::vector<uint32_t>;

struct Made { bool some = false; Topology topology = Topology::Undefined; List indices; };
static Made make(Primitive p, Shading shading, uint32_t count, List given = {}) {
    Made m;
    m.indices = std::move(given);
    m.some = vtx::assemble(p, shading, count, m.indices, m.topology);
    return m;
}
static bool is(const Made& m, Topology topology, const List& indices) {
    const bool same = m.some && m.topology == topology && m.indices == indices;
    if (!same) { std::printf("  topology %u:", uint32_t(m.topology)); for (const uint32_t i : m.indices) std::printf(" %u", i); std::printf("\n"); }
    return same;
}

TEST_CASE(smooth) {
    CHECK(is(make(Primitive::Points, Shading::Smooth, 3), Topology::PointList, {}));
    CHECK(is(make(Primitive::Lines, Shading::Smooth, 4), Topology::LineList, {}));
    CHECK(is(make(Primitive::LineStrip, Shading::Smooth, 4), Topology::LineStrip, {}));
    CHECK(is(make(Primitive::LineLoop, Shading::Smooth, 4), Topology::LineStrip, {0, 1, 2, 3, 0}));
    CHECK(is(make(Primitive::Triangles, Shading::Smooth, 6), Topology::TriangleList, {}));
    CHECK(is(make(Primitive::TriangleStrip, Shading::Smooth, 5), Topology::TriangleStrip, {}));
    CHECK(is(make(Primitive::TriangleFan, Shading::Smooth, 5), Topology::TriangleList, {0, 1, 2, 0, 2, 3, 0, 3, 4}));
    CHECK(is(make(Primitive::Polygon, Shading::Smooth, 5), Topology::TriangleList, {0, 1, 2, 0, 2, 3, 0, 3, 4}));
    CHECK(is(make(Primitive::Quads, Shading::Smooth, 8), Topology::TriangleList, {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7}));
    CHECK(is(make(Primitive::QuadStrip, Shading::Smooth, 6), Topology::TriangleList, {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5}));
}

// Vertices that do not make a whole primitive are left out.
TEST_CASE(leftovers) {
    const struct { Primitive primitive; uint32_t least; } all[] = {{Primitive::Points, 1}, {Primitive::Lines, 2}, {Primitive::LineLoop, 2}, {Primitive::LineStrip, 2}, {Primitive::Triangles, 3},
        {Primitive::TriangleStrip, 3}, {Primitive::TriangleFan, 3}, {Primitive::Quads, 4}, {Primitive::QuadStrip, 4}, {Primitive::Polygon, 3}};
    for (const auto& one : all) {
        for (const Shading shading : {Shading::Smooth, Shading::FlatFirst, Shading::FlatLast}) {
            CHECK(make(one.primitive, shading, one.least).some);
            CHECK(!make(one.primitive, shading, one.least - 1).some);
            CHECK(!make(one.primitive, shading, 0).some);
        }
    }
    CHECK(is(make(Primitive::Quads, Shading::Smooth, 7), Topology::TriangleList, {0, 1, 2, 0, 2, 3}));
    CHECK(is(make(Primitive::QuadStrip, Shading::Smooth, 5), Topology::TriangleList, {0, 1, 2, 2, 1, 3}));
    CHECK(is(make(Primitive::Lines, Shading::FlatLast, 5), Topology::LineList, {1, 0, 3, 2}));
    CHECK(is(make(Primitive::Triangles, Shading::FlatLast, 5), Topology::TriangleList, {2, 0, 1}));
}

TEST_CASE(flat_lines) {
    CHECK(is(make(Primitive::Lines, Shading::FlatFirst, 4), Topology::LineList, {}));
    CHECK(is(make(Primitive::LineStrip, Shading::FlatFirst, 4), Topology::LineStrip, {}));
    CHECK(is(make(Primitive::LineLoop, Shading::FlatFirst, 3), Topology::LineStrip, {0, 1, 2, 0}));
    CHECK(is(make(Primitive::Lines, Shading::FlatLast, 4), Topology::LineList, {1, 0, 3, 2}));
    CHECK(is(make(Primitive::LineStrip, Shading::FlatLast, 4), Topology::LineList, {1, 0, 2, 1, 3, 2}));
    CHECK(is(make(Primitive::LineLoop, Shading::FlatLast, 3), Topology::LineList, {1, 0, 2, 1, 0, 2}));
}

// ---- flat triangles, whatever the order in which they come out: each one has its vertex in front and goes round as the chip's does

using Triangle = std::array<uint32_t, 3>;
static Triangle turned_to(const Triangle& t, uint32_t front) { return t[0] == front ? t : t[1] == front ? Triangle{t[1], t[2], t[0]} : Triangle{t[2], t[0], t[1]}; }

static bool triangles_are(Primitive p, Shading shading, uint32_t count, const std::vector<std::pair<Triangle, uint32_t>>& expected) {
    const Made m = make(p, shading, count);
    if (!m.some || m.topology != Topology::TriangleList) return false;
    List list = m.indices;
    if (list.empty()) for (uint32_t n = 0; n < count / 3 * 3; ++n) list.push_back(n);               // in order
    if (list.size() != 3 * expected.size()) return false;
    for (size_t n = 0; n < expected.size(); ++n) if (Triangle{list[3 * n], list[3 * n + 1], list[3 * n + 2]} != turned_to(expected[n].first, expected[n].second)) return false;
    return true;
}

TEST_CASE(flat_triangles) {
    for (const bool first : {true, false}) {
        const Shading shading = first ? Shading::FlatFirst : Shading::FlatLast;
        std::vector<std::pair<Triangle, uint32_t>> list, strip, fan, polygon;
        for (uint32_t n = 0; n < 9; n += 3) list.push_back({{n, n + 1, n + 2}, first ? n : n + 2});
        for (uint32_t n = 0; n < 7; ++n) strip.push_back({n & 1 ? Triangle{n + 1, n, n + 2} : Triangle{n, n + 1, n + 2}, first ? n : n + 2});
        for (uint32_t n = 1; n < 8; ++n) fan.push_back({{0, n, n + 1}, first ? n : n + 1});
        for (uint32_t n = 1; n < 8; ++n) polygon.push_back({{0, n, n + 1}, 0});
        CHECK(triangles_are(Primitive::Triangles, shading, 9, list));
        CHECK(triangles_are(Primitive::TriangleStrip, shading, 9, strip));
        CHECK(triangles_are(Primitive::TriangleFan, shading, 9, fan));
        CHECK(triangles_are(Primitive::Polygon, shading, 9, polygon));
    }
}

// A flat quad has the colour of its last vertex, whatever the setting says. Both halves begin with it, go round like the quad, and cover it.
TEST_CASE(flat_quads) {
    for (const Primitive p : {Primitive::Quads, Primitive::QuadStrip}) {
        for (const Shading shading : {Shading::FlatFirst, Shading::FlatLast}) {
            const Made m = make(p, shading, 8);
            CHECK(m.some && m.topology == Topology::TriangleList);
            const uint32_t quads = p == Primitive::Quads ? 2 : 3;
            CHECK_EQ(m.indices.size(), size_t(6 * quads));
            if (m.indices.size() != 6 * quads) continue;
            for (uint32_t q = 0; q < quads; ++q) {
                const uint32_t n = p == Primitive::Quads ? 4 * q : 2 * q, last = n + 3;
                const std::array<uint32_t, 4> round = p == Primitive::Quads ? std::array{n, n + 1, n + 2, n + 3} : std::array{n, n + 1, n + 3, n + 2};
                const auto place = [&](uint32_t vertex) { return uint32_t(std::find(round.begin(), round.end(), vertex) - round.begin()); };
                std::array<unsigned, 4> uses{};
                for (uint32_t t = 0; t < 2; ++t) {
                    const uint32_t* corner = &m.indices[6 * q + 3 * t];
                    CHECK_EQ(corner[0], last);
                    CHECK(place(corner[0]) < 4 && place(corner[1]) < 4 && place(corner[2]) < 4);
                    CHECK((place(corner[1]) + 4 - place(corner[0])) % 4 < (place(corner[2]) + 4 - place(corner[0])) % 4);       // the way round
                    for (uint32_t k = 0; k < 3; ++k) ++uses[place(corner[k]) & 3];
                }
                // Two corners belong to both halves, and lie across from each other.
                CHECK_EQ(uses[place(last)], 2u);
                CHECK_EQ(uses[(place(last) + 2) & 3], 2u);
            }
        }
    }
}

// The same through indices.
TEST_CASE(given_indices) {
    CHECK(is(make(Primitive::Triangles, Shading::Smooth, 3, {7, 5, 9}), Topology::TriangleList, {7, 5, 9}));
    CHECK(is(make(Primitive::Quads, Shading::Smooth, 4, {7, 5, 9, 2}), Topology::TriangleList, {7, 5, 9, 7, 9, 2}));
    CHECK(is(make(Primitive::LineLoop, Shading::Smooth, 3, {7, 5, 9}), Topology::LineStrip, {7, 5, 9, 7}));
    CHECK(is(make(Primitive::TriangleStrip, Shading::FlatFirst, 4, {7, 5, 9, 2}), Topology::TriangleList, {7, 5, 9, 5, 2, 9}));
}

TEST_CASE(shading) {
    KelvinState s;
    CHECK(vtx::shading_of(s) == Shading::Smooth);
    s.registers[kShadeMode / 4] = 0x1D01;
    CHECK(vtx::shading_of(s) == Shading::Smooth);
    s.registers[kShadeMode / 4] = 0x1D00;
    CHECK(vtx::shading_of(s) == Shading::FlatLast);
    s.registers[kProvokingVertex / 4] = 1;
    CHECK(vtx::shading_of(s) == Shading::FlatFirst);
}

TEST_MAIN_BEGIN
    RUN(smooth);
    RUN(leftovers);
    RUN(flat_lines);
    RUN(flat_triangles);
    RUN(flat_quads);
    RUN(given_indices);
    RUN(shading);
TEST_MAIN_END
