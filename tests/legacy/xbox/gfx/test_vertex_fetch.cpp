// Vertices from memory, from the stream and by hand: every element type with every number of components, two memory objects, ranges, indices near and far, and what happens
// with an array that is not there.
#include "test_vertex_words.hpp"

#include "legacy/xbox/test_machine.hpp"

using namespace xbox_test;
namespace gfx = nue::legacy::xbox::gfx;
using gfx::Batch;
using gfx::Primitive;
using gfx::Vertices;
using nue::d3d11x::Topology;

namespace {

enum Type : uint32_t { kColorBytes = 0, kNormalShorts = 1, kFloats = 2, kBytes = 4, kShorts = 5, kPacked = 6 };

void array(KelvinState& s, uint32_t attribute, uint32_t type, uint32_t components, uint32_t stride, uint32_t offset) {
    set(s, gfx::kVertexArrayFormat + 4 * attribute, type | components << 4 | stride << 8);
    set(s, gfx::kVertexArrayOffset + 4 * attribute, offset);
}
template <class T> void put(TestMachine& machine, uint32_t at, std::initializer_list<T> values) { for (const T v : values) { std::memcpy(&machine.bytes[at], &v, sizeof v); at += sizeof v; } }

Batch ranges(std::initializer_list<Batch::Range> r, Primitive p = Primitive::Points) { Batch b; b.primitive = p; b.ranges = r; return b; }
Batch indexed(std::vector<uint32_t> i, Primitive p = Primitive::Points) { Batch b; b.primitive = p; b.indices = std::move(i); return b; }

}  // namespace

// One element of each kind, with bytes behind it that must not be taken for a component.
TEST_CASE(every_format) {
    TestMachine machine;
    const auto one = [&](uint32_t type, uint32_t components) {
        KelvinState s;
        array(s, 0, type, components, 64, 0x100);
        Vertices v;
        CHECK(gfx::fetch_vertices(s, ranges({{0, 1}}), machine, v));
        CHECK_EQ(v.count, 1u);
        CHECK_EQ(v.attributes, 1u);
        return v.values.empty() ? Vec4{} : v.values[0];
    };
    put<float>(machine, 0x100, {1.5f, -2, 1e10f, 0.25f, 9});
    CHECK(one(kFloats, 1) == (Vec4{1.5f, 0, 0, 1}));
    CHECK(one(kFloats, 2) == (Vec4{1.5f, -2, 0, 1}));
    CHECK(one(kFloats, 3) == (Vec4{1.5f, -2, 1e10f, 1}));
    CHECK(one(kFloats, 4) == (Vec4{1.5f, -2, 1e10f, 0.25f}));
    CHECK(one(kFloats, 7) == (Vec4{1.5f, -2, 0, 1e10f}));           // x, y and w
    put<uint8_t>(machine, 0x100, {255, 51, 0, 102, 255});
    CHECK(one(kBytes, 1) == (Vec4{1, 0, 0, 1}));
    CHECK(one(kBytes, 2) == (Vec4{1, 0.2f, 0, 1}));
    CHECK(one(kBytes, 3) == (Vec4{1, 0.2f, 0, 1}));
    CHECK(one(kBytes, 4) == (Vec4{1, 0.2f, 0, 0.4f}));
    CHECK(one(kColorBytes, 4) == (Vec4{0, 0.2f, 1, 0.4f}));         // blue comes first
    put<int16_t>(machine, 0x100, {32767, -32767, 0, -32768, 5});
    CHECK(one(kNormalShorts, 1) == (Vec4{1, 0, 0, 1}));
    CHECK(one(kNormalShorts, 2) == (Vec4{1, -1, 0, 1}));
    CHECK(one(kNormalShorts, 3) == (Vec4{1, -1, 0, 1}));
    CHECK(one(kNormalShorts, 4) == (Vec4{1, -1, 0, -1}));
    CHECK(one(kShorts, 1) == (Vec4{32767, 0, 0, 1}));
    CHECK(one(kShorts, 2) == (Vec4{32767, -32767, 0, 1}));
    CHECK(one(kShorts, 3) == (Vec4{32767, -32767, 0, 1}));
    CHECK(one(kShorts, 4) == (Vec4{32767, -32767, 0, -32768}));
    put<uint32_t>(machine, 0x100, {1023u | 0x401u << 11 | 511u << 22});                              // 1023, -1023, 511
    CHECK(one(kPacked, 1) == (Vec4{1, -1, 1, 1}));
    put<uint32_t>(machine, 0x100, {0x400u | 0u << 11 | 0x200u << 22});                               // -1024, 0, -512
    CHECK(one(kPacked, 1) == (Vec4{-1, 0, -1, 1}));
}

TEST_CASE(interleaved_and_apart) {
    TestMachine machine;
    KelvinState s;
    s.vertex_a = {0x1000, 0xFFFF};
    s.vertex_b = {0x20000, 0xFFFF};
    array(s, 0, kFloats, 3, 16, 0x10);                              // positions and colours together
    array(s, 3, kColorBytes, 4, 16, 0x1C);
    array(s, 9, kShorts, 2, 4, 0x80000008);                         // texture coordinates by themselves, in the second memory object
    array(s, 10, kFloats, 0, 8, 0);                                 // off
    for (uint32_t n = 0; n < 100; ++n) {
        put<float>(machine, 0x1010 + 16 * n, {float(n), float(n) + 0.5f, -float(n)});
        put<uint8_t>(machine, 0x101C + 16 * n, {uint8_t(n), 0, 0, 255});
        put<int16_t>(machine, 0x20008 + 4 * n, {int16_t(-int32_t(n)), int16_t(7 * n)});
    }
    const auto right = [](const Vertices& v, uint32_t at, uint32_t n) {
        return v.values[3 * at] == Vec4{float(n), float(n) + 0.5f, -float(n), 1} && v.values[3 * at + 1] == Vec4{0, 0, float(n) / 255.0f, 1} && v.values[3 * at + 2] == Vec4{-float(n), float(7 * n), 0, 1};
    };
    const auto check = [&](const Batch& batch, const std::vector<uint32_t>& vertices, const std::vector<uint32_t>& indices) {
        Vertices v;
        v.indices = {1, 2, 3};                                      // of the draw before
        CHECK(gfx::fetch_vertices(s, batch, machine, v));
        CHECK_EQ(v.attributes, 1u | 1u << 3 | 1u << 9);
        CHECK_EQ(v.count, uint32_t(vertices.size()));
        CHECK_EQ(v.values.size(), 3 * vertices.size());
        CHECK(v.indices == indices);
        if (v.values.size() != 3 * vertices.size()) return;
        for (uint32_t n = 0; n < vertices.size(); ++n) CHECK(right(v, n, vertices[n]));
    };
    check(ranges({{0, 3}}), {0, 1, 2}, {});
    check(ranges({{5, 2}, {90, 3}, {0, 0}, {1, 1}}), {5, 6, 90, 91, 92, 1}, {});
    check(indexed({4, 2, 4, 3, 9}), {2, 3, 4, 9}, {2, 0, 2, 1, 3});                                  // each once, in the order of the memory
    check(indexed({4, 3, 2, 1}, Primitive::Quads), {1, 2, 3, 4}, {3, 2, 1, 3, 1, 0});
    check(ranges({{10, 4}}, Primitive::Quads), {10, 11, 12, 13}, {0, 1, 2, 0, 2, 3});
    check(ranges({{10, 2}, {20, 2}}, Primitive::TriangleFan), {10, 11, 20, 21}, {0, 1, 2, 0, 2, 3});

    // The first vertices again, as a renderer that keeps its storage would ask.
    Vertices v;
    CHECK(gfx::fetch_vertices(s, ranges({{0, 100}}), machine, v));
    CHECK(gfx::fetch_vertices(s, ranges({{50, 1}}), machine, v));
    CHECK_EQ(v.values.size(), size_t(3));
    CHECK(right(v, 0, 50));
    CHECK(machine.logged.empty());
}

// Indices with a gap of a hundred thousand vertices: only what they name is read, so nothing between them has to be there.
TEST_CASE(indices_far_apart) {
    TestMachine machine;
    KelvinState s;
    array(s, 0, kFloats, 1, 4, 0);
    for (const uint32_t n : {0u, 1u, 100000u, 200000u}) put<float>(machine, 4 * n, {float(n)});
    Vertices v;
    CHECK(gfx::fetch_vertices(s, indexed({200000, 0, 100000, 1, 200000, 0}, Primitive::Triangles), machine, v));
    CHECK_EQ(v.count, 4u);
    CHECK(v.values == (std::vector<Vec4>{{0, 0, 0, 1}, {1, 0, 0, 1}, {100000, 0, 0, 1}, {200000, 0, 0, 1}}));
    CHECK(v.indices == (std::vector<uint32_t>{3, 0, 2, 1, 3, 0}));
}

// Without a stride every vertex has the first element.
TEST_CASE(no_stride) {
    TestMachine machine;
    KelvinState s;
    array(s, 0, kShorts, 1, 2, 0x40);
    array(s, 3, kBytes, 4, 0, 0x80);
    put<int16_t>(machine, 0x40, {1, 2, 3});
    put<uint8_t>(machine, 0x80, {255, 0, 255, 0, 51, 51, 51, 51});
    Vertices v;
    CHECK(gfx::fetch_vertices(s, ranges({{0, 3}}, Primitive::Triangles), machine, v));
    CHECK(v.values == (std::vector<Vec4>{{1, 0, 0, 1}, {1, 0, 1, 0}, {2, 0, 0, 1}, {1, 0, 1, 0}, {3, 0, 0, 1}, {1, 0, 1, 0}}));
    CHECK(v.topology == Topology::TriangleList);
}

// Each attribute of the stream begins at a word. The strides say nothing there, and half a vertex at the end is none.
TEST_CASE(from_the_stream) {
    TestMachine machine;
    KelvinState s;
    array(s, 0, kFloats, 2, 99, 0x12345);
    array(s, 2, kNormalShorts, 3, 0, 0);
    array(s, 3, kBytes, 3, 0, 0);
    array(s, 9, kFloats, 1, 0, 0);
    Batch b;
    b.primitive = Primitive::Lines;
    for (uint32_t n = 0; n < 2; ++n) {
        const auto f = [&](float v) { b.inline_words.push_back(std::bit_cast<uint32_t>(v)); };
        f(float(n));
        f(2.5f);
        b.inline_words.insert(b.inline_words.end(), {0x00007FFFu, 0xABCD8001u, 0xFFFF0033u | n << 8});       // 1, 0, -1 and a word that is half filled; 0.2, n / 255, 1
        f(-1);
    }
    b.inline_words.insert(b.inline_words.end(), {1, 2, 3});
    Vertices v;
    CHECK(gfx::fetch_vertices(s, b, machine, v));
    CHECK_EQ(v.count, 2u);
    CHECK_EQ(v.attributes, 1u | 1u << 2 | 1u << 3 | 1u << 9);
    CHECK(v.values == (std::vector<Vec4>{{0, 2.5f, 0, 1}, {1, 0, -1, 1}, {0.2f, 0, 1, 1}, {-1, 0, 0, 1}, {1, 2.5f, 0, 1}, {1, 0, -1, 1}, {0.2f, 1 / 255.0f, 1, 1}, {-1, 0, 0, 1}}));
    CHECK(v.topology == Topology::LineList && v.indices.empty());
    b.inline_words.resize(11);
    CHECK(!gfx::fetch_vertices(s, b, machine, v));                  // one vertex is no line
    CHECK_EQ(v.count, 0u);
}

// Vertices by hand bring all sixteen attributes; the ones that never change stay among the constants. Arrays that are on at the same time are not looked at.
TEST_CASE(by_hand) {
    TestMachine machine;
    KelvinState s;
    array(s, 0, kFloats, 4, 16, 0xFFFFFF);
    Batch b;
    b.primitive = Primitive::QuadStrip;
    for (uint32_t n = 0; n < 4; ++n) {
        std::array<Vec4, 16> v{};
        v[0] = {float(n), 1, 2, 1};
        v[3] = {0, float(n) / 4, 0, 1};
        v[9] = {5, 5, 5, 5};
        v[13] = {n < 2 ? 1.0f : 0.0f, 0, 0, 0};
        b.vertices.push_back(v);
    }
    s.attribute = b.vertices.back();                                // the present values are those of the last vertex
    Vertices v;
    CHECK(gfx::fetch_vertices(s, b, machine, v));
    CHECK_EQ(v.attributes, 1u | 1u << 3 | 1u << 13);
    CHECK_EQ(v.count, 4u);
    CHECK_EQ(v.values.size(), size_t(12));
    CHECK(v.values[3] == (Vec4{1, 1, 2, 1}) && v.values[4] == (Vec4{0, 0.25f, 0, 1}) && v.values[5] == (Vec4{1, 0, 0, 0}) && v.values[11] == (Vec4{0, 0, 0, 0}));
    CHECK(v.indices == (std::vector<uint32_t>{0, 1, 2, 2, 1, 3}));

    s.attribute[9] = {5, 5, 5, 6};                                  // set again after the last vertex: then the old value has to come with each one
    CHECK(gfx::fetch_vertices(s, b, machine, v));
    CHECK_EQ(v.attributes, 1u | 1u << 3 | 1u << 9 | 1u << 13);
}

TEST_CASE(nothing_to_draw) {
    TestMachine machine;
    KelvinState s;
    Vertices v;
    CHECK(!gfx::fetch_vertices(s, ranges({{0, 3}}), machine, v));   // no array is on
    CHECK(!gfx::fetch_vertices(s, indexed({0, 1, 2}), machine, v));
    array(s, 0, kFloats, 3, 12, 0);
    CHECK(!gfx::fetch_vertices(s, Batch(), machine, v));
    CHECK(!gfx::fetch_vertices(s, ranges({{0, 0}}), machine, v));
    CHECK(!gfx::fetch_vertices(s, ranges({{0, 2}}, Primitive::Triangles), machine, v));
    CHECK(v.values.empty() && v.indices.empty() && !v.count && !v.attributes);
    CHECK(machine.logged.empty());
}

// An array that ends beyond RAM: no draw, and one line in the log however often it happens. The same for a type that the chip does not have, without its attribute.
TEST_CASE(arrays_that_are_not_there) {
    TestMachine machine;                                            // 1 MiB
    KelvinState s;
    array(s, 0, kFloats, 4, 16, 0xFFFE0);
    Vertices v;
    CHECK(gfx::fetch_vertices(s, ranges({{0, 2}}), machine, v));
    CHECK(!gfx::fetch_vertices(s, ranges({{0, 3}}), machine, v));
    CHECK(!gfx::fetch_vertices(s, ranges({{0x0FFFFFFF, 1}}), machine, v));
    CHECK(!gfx::fetch_vertices(s, indexed({0, 0xFFFFFFFF}), machine, v));
    CHECK_EQ(machine.logged.size(), size_t(1));
    CHECK(machine.logged.size() == 1 && machine.logged[0].find("lies outside RAM") != std::string::npos);

    machine.logged.clear();
    array(s, 0, kFloats, 1, 4, 0);
    array(s, 3, 3, 4, 4, 0);
    for (unsigned n = 0; n < 3; ++n) CHECK(gfx::fetch_vertices(s, ranges({{0, 2}}), machine, v));
    CHECK_EQ(v.attributes, 1u);
    CHECK_EQ(machine.logged.size(), size_t(1));
}

// Two pages of the console's memory that have changed places in the host's: an element across their border comes in two pieces.
TEST_CASE(pages_apart) {
    TestMachine machine;
    machine.ram().set_page(1, machine.bytes.data() + 0x5000);
    machine.ram().set_page(5, machine.bytes.data() + 0x1000);
    KelvinState s;
    array(s, 0, kFloats, 4, 16, 0xFF8);
    const Vec4 before{1, 2, 3, 4}, after{5, 6, 7, 8};
    CHECK(machine.ram().write(0xFF8, &before, 16));
    CHECK(machine.ram().write(0x1008, &after, 16));
    CHECK(machine.ram().at(0xFF8, 16) == nullptr);
    Vertices v;
    CHECK(gfx::fetch_vertices(s, ranges({{0, 2}}), machine, v));
    CHECK(v.values == (std::vector<Vec4>{before, after}));
}

TEST_MAIN_BEGIN
    RUN(every_format);
    RUN(interleaved_and_apart);
    RUN(indices_far_apart);
    RUN(no_stride);
    RUN(from_the_stream);
    RUN(by_hand);
    RUN(nothing_to_draw);
    RUN(arrays_that_are_not_there);
    RUN(pages_apart);
TEST_MAIN_END
