// Vertices written to memory (the vertex program as a compute program), and geometry programs with their two rings.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using latte::BufferUse;

namespace {
uint32_t buffer_binding(const Machine& m, BufferUse::Kind kind, uint32_t index) {
    for (const BufferUse& b : m.program.buffers) {
        if (b.kind == kind && b.index == index) return m.binding(kind == BufferUse::Stream ? d3d11x::BindingKind::StorageBuffer : d3d11x::BindingKind::StorageRead, b.slot);
    }
    CHECK(false);
    return 0xFFFFFFFF;
}
std::vector<std::byte> bytes_of(const std::vector<uint8_t>& from) {
    std::vector<std::byte> v;
    for (const uint8_t b : from) v.push_back(std::byte(b));
    while (v.size() % 4) v.push_back(std::byte(0));
    return v;
}
std::vector<uint32_t> words_of(const std::vector<std::byte>& from) { std::vector<uint32_t> v(from.size() / 4); std::memcpy(v.data(), from.data(), v.size() * 4); return v; }

// Two attributes; twice the first goes to buffer 0, the number of the vertex and the second attribute to buffer 2.
ShaderKey stream_key(uint32_t stride, uint32_t offset) {
    Program p;
    p.flow(CALL_FS);
    p.alu({{op(op2::ADD, x(3), r(1, 0), r(1, 0)), op(op2::ADD, y(3), r(1, 1), r(1, 1))}, {mov(x(4), r(0, 0)), mov(y(4), r(2, 0)), mov(z(4), r(0, 3))}});
    p.memory(STREAM0, 0, 3, 3).memory(STREAM2, 1, 4, 7).memory(STREAM1, 0, 4, 15).export_position(3);
    ShaderKey k = vertex_key(p);
    k.stage = d3d11x::Stage::Compute;
    k.semantics[0] = 0; k.semantics[1] = 1;
    const std::vector<latte::AttribStream> streams = {{0, 0, offset, 0x0D, 0, 0, 0x00010405, 3}, {1, 4, 0, 0x05 | 0x100, 1, 1, 0x00040404, 3}};
    CHECK(latte::read_fetch_shader(latte::make_fetch_shader(streams), k.fetch, nullptr));
    k.stream.buffers = 0b101;                                                          // buffer 1 is closed
    k.stream.strides = {3, 1, 5, 0};
    k.stream.attribute_strides[0] = stride;
    k.stream.attribute_strides[4] = 4;
    return k;
}
}  // namespace

TEST_CASE(vertices_to_memory) {
    for (const bool indexed : {false, true}) {
        for (const auto& [stride, offset] : {std::array<uint32_t, 2>{8, 0}, std::array<uint32_t, 2>{20, 12}, std::array<uint32_t, 2>{14, 2}, std::array<uint32_t, 2>{9, 1}}) {
            ShaderKey k = stream_key(stride, offset);
            k.stream.indexed = indexed;
            Machine m(k);
            if (!m.ready) return;
            CHECK_EQ(m.program.shader.group_size[0], 64u);
            CHECK_EQ(m.program.buffers.size(), size_t(indexed ? 5 : 4));
            std::vector<uint8_t> vertices(offset), instances;
            for (uint32_t n = 0; n < 12; ++n) {
                put_be(vertices, bits(float(n))); put_be(vertices, bits(float(n) + 0.5f));
                vertices.resize(offset + (n + 1) * stride);
            }
            for (uint32_t n = 0; n < 8; ++n) put_be(instances, 1000 + n);
            m.call.buffers[buffer_binding(m, BufferUse::Attributes, 0)] = bytes_of(vertices);
            m.call.buffers[buffer_binding(m, BufferUse::Attributes, 4)] = bytes_of(instances);
            const uint32_t indices[8] = {9, 9, 3, 0, 5, 1, 2, 2};
            if (indexed) m.call.buffers[buffer_binding(m, BufferUse::Indices, 0)] = shaders_kit::bytes_of(std::vector<uint32_t>(indices, indices + 8));
            const uint32_t to_0 = buffer_binding(m, BufferUse::Stream, 0), to_2 = buffer_binding(m, BufferUse::Stream, 2);
            m.call.buffers[to_0] = shaders_kit::bytes_of(std::vector<uint32_t>(24, 0xCCCCCCCC));
            m.call.buffers[to_2] = shaders_kit::bytes_of(std::vector<uint32_t>(32, 0xCCCCCCCC));
            m.layer.base_vertex = 1; m.layer.first_instance = 2;
            m.layer.stream_first = 2; m.layer.stream_count = 4; m.layer.stream_instance = 3;
            m.layer.stream_offset[0] = 5; m.layer.stream_offset[2] = 7;
            std::vector<uint32_t> first(24, 0xCCCCCCCC), second(32, 0xCCCCCCCC);
            for (uint32_t n = 0; n < 6; ++n) {                                         // two more than asked for: they do nothing
                m.call.builtins[spirv::BiGlobalInvocationId] = {n, 0, 0, 0};
                m.run();
                if (n >= 4) continue;
                const uint32_t vertex = indexed ? indices[2 + n] : 2 + n;
                first[5 + n * 3] = bits(float(vertex + 1) * 2); first[5 + n * 3 + 1] = bits((float(vertex + 1) + 0.5f) * 2);
                second[7 + n * 5 + 1] = vertex; second[7 + n * 5 + 2] = 1000 + 2 + 3; second[7 + n * 5 + 3] = 3;
            }
            CHECK(words_of(m.call.buffers[to_0]) == first);
            CHECK(words_of(m.call.buffers[to_2]) == second);
        }
    }
}

TEST_CASE(places_with_an_index) {
    // WRITE_IND: a register says how many elements further. And two registers one after the other.
    Program p;
    p.alu({{mov(x(5), lit(2u))}, {mov(x(1), lit(1.0f))}, {mov(x(2), lit(2.0f))}});
    p.memory(STREAM3, 1, 1, 1, 2, 5, 2);
    ShaderKey k = vertex_key(p);
    k.stage = d3d11x::Stage::Compute;
    k.stream.buffers = 8;
    k.stream.strides[3] = 1;
    Machine m(k);
    if (!m.ready) return;
    const uint32_t to = buffer_binding(m, BufferUse::Stream, 3);
    m.call.buffers[to] = shaders_kit::bytes_of(std::vector<uint32_t>(12));
    m.layer.stream_count = 1;
    m.run();
    std::vector<uint32_t> expected(12);
    expected[1 + 4] = bits(1); expected[1 + 4 + 2] = bits(2);
    CHECK(words_of(m.call.buffers[to]) == expected);
}

TEST_CASE(drawing_does_not_write) {
    ShaderKey k = stream_key(8, 0);
    k.stage = d3d11x::Stage::Vertex;
    k.stream = {};
    Machine m(k);
    CHECK(m.program.buffers.empty());
}

// ---- geometry

TEST_CASE(a_vertex_program_that_feeds_a_ring) {
    Program p;
    p.alu({{mov(x(1), lit(1.0f)), mov(y(1), lit(2.0f)), mov(z(1), lit(3.0f)), mov(w(1), lit(4.0f))}, {mov(x(2), lit(5u)), mov(w(2), lit(8u))}});
    p.memory(RING, 0, 1, 15, 2);
    ShaderKey k = vertex_key(p);
    k.rings.vertex_item = 8;
    Machine m(k);
    m.run();
    CHECK_EQ(m.call.outputs.size(), size_t(2));
    for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(m.word(0, n), bits(float(n + 1)));
    CHECK_EQ(m.word(1, 0), 5u);
    CHECK_EQ(m.word(1, 3), 8u);
    k.rings.vertex_item = 4;
    refused(k, "SQ_ESGS_RING_ITEMSIZE");
    k.rings.vertex_item = 0;
    refused(k, "no ring");
}

// The evaluator has no vertices to give away. With each OpEmitVertex left out, what is in the outputs at the end is the last vertex.
static void keep_last_vertex(Machine& m, uint32_t expected_emits, uint32_t expected_cuts) {
    std::vector<uint32_t> words = m.program.shader.spirv;
    uint32_t emits = 0, cuts = 0;
    for (size_t at = 5; at < words.size(); at += words[at] >> 16) {
        const uint32_t which = words[at] & 0xFFFF;
        emits += which == spirv::OpEmitVertex; cuts += which == spirv::OpEndPrimitive;
        if (which == spirv::OpEmitVertex || which == spirv::OpEndPrimitive) words[at] = 1u << 16;      // OpNop
    }
    CHECK_EQ(emits, expected_emits);
    CHECK_EQ(cuts, expected_cuts);
    std::string error;
    CHECK(m.evaluator.load(words, &error));
    CHECK_STR(error.c_str(), "");
}

TEST_CASE(a_geometry_program) {
    // Hands the vertices of a triangle on, as many as loop constant 0 says: the first vec4, its x one more, and the second, with the number of the triangle in its w.
    // R2.x the vertex that is read, R5.x where it is written, in vec4s: two for each vertex.
    Program p, copy;
    Vtx a, b;
    a.buffer = b.buffer = 0x9F; a.source = b.source = 2; a.target = 3; b.target = 4; b.offset = 16;
    p.alu({{mov(x(2), zero()), mov(x(5), zero())}});
    p.flow(LOOP_START, 8);
    p.vtx({a, b});
    p.alu({{op(op2::ADD, x(3), r(3, 0), one()), mov(w(4), r(0, 2))}});
    p.memory(RING, 0, 3, 15, 2, 5);
    p.flow(EMIT_VERTEX);
    p.alu({{op(op2::ADD_INT, x(2), r(2, 0), one_int()), op(op2::ADD_INT, x(5), r(5, 0), lit(2u))}});
    p.flow(LOOP_END, 2);
    p.flow(CUT_VERTEX);
    a.source = b.source = 0;
    copy.vtx({a, b}).export_position(3).export_parameter(0, 4);

    ShaderKey k = vertex_key(p);
    k.stage = d3d11x::Stage::Geometry;
    k.primitive = 4;
    k.rings.vertex_item = 8; k.rings.geometry_vertex = 8; k.rings.geometry_item = 24; k.rings.output = 2;
    k.rings.copy = copy.words();
    k.outputs[0] = 1;
    Machine m(k);
    if (!m.ready) return;
    keep_last_vertex(m, 1, 1);
    // Vertex v of input n is at location n + v for the evaluator, so that what is there depends on the sum only.
    for (uint32_t n = 0; n < 4; ++n) m.call.inputs[n] = floats(float(n * 10), float(n * 10 + 1), float(n * 10 + 2), float(n * 10 + 3));
    m.call.builtins[spirv::BiPrimitiveId] = {77, 0, 0, 0};
    for (uint32_t vertices = 1; vertices <= 3; ++vertices) {
        m.layer.loops[0] = vertices | 1u << 24;
        m.run();
        const float v = float(vertices - 1) * 10;
        CHECK_NEAR(m.call.position[0], v + 1, 0);
        for (uint32_t n = 1; n < 4; ++n) CHECK_NEAR(m.call.position[n], v + float(n), 0);
        for (uint32_t n = 0; n < 3; ++n) CHECK_NEAR(m.number(0, n), v + 10 + float(n), 0);
        CHECK_EQ(m.word(0, 3), 77u);
    }

    ShaderKey other = k;
    other.primitive = 0x11;
    refused(other, "primitive mode 17");
    other = k;
    other.rings.geometry_vertex = 0;
    refused(other, "ring items");
    other = k;
    other.rings.copy.clear();
    refused(other, "empty");
    // What trim() leaves is enough for the same program.
    other = k;
    other.semantics.fill(3); other.targets.fill(1); other.registers = 9;
    latte::trim(other);
    CHECK(latte::translate(other).shader.spirv == m.program.shader.spirv);
}

TEST_CASE(points_from_a_geometry_program) {
    Program p, copy;
    p.memory(RING, 0, 0, 15).flow(EMIT_CUT_VERTEX);
    Vtx a;
    a.buffer = 0x9F; a.target = 1;
    copy.vtx({a}).export_position(1);
    ShaderKey k = vertex_key(p);
    k.stage = d3d11x::Stage::Geometry;
    k.rings.vertex_item = 4; k.rings.geometry_vertex = 4; k.rings.geometry_item = 4;
    k.rings.copy = copy.words();
    for (const uint32_t primitive : {1u, 2u, 4u, 10u, 12u}) for (uint32_t output = 0; output < 3; ++output) {
        k.primitive = primitive;
        k.rings.output = output;
        const Machine m(k);
        CHECK(m.ready);
    }
}

TEST_CASE(layer_viewport_and_size_of_a_point) {
    Program p, copy;
    p.alu({{mov(x(1), lit(1.0f)), mov(w(1), lit(2.0f))}, {mov(x(2), lit(6.0f)), mov(z(2), lit(3u)), mov(w(2), lit(2u))}});
    p.memory(RING, 0, 1, 15, 2).flow(EMIT_VERTEX);
    Vtx a, b;
    a.buffer = b.buffer = 0x9F; a.target = 1; b.target = 2; b.offset = 16;
    copy.vtx({a, b}).export_position(1, 60, 2);
    ShaderKey k = vertex_key(p);
    k.stage = d3d11x::Stage::Geometry;
    k.primitive = 1;
    k.rings.vertex_item = 4; k.rings.geometry_vertex = 8; k.rings.geometry_item = 8;
    k.rings.copy = copy.words();
    k.output_control = 1u << 16 | 1u << 18 | 1u << 19 | 1u << 21;
    Machine m(k);
    if (!m.ready) return;
    keep_last_vertex(m, 1, 0);
    m.run();
    CHECK_NEAR(m.call.position[3], 2, 0);
    CHECK_NEAR(m.call.point_size, 6, 0);
    CHECK_EQ(m.call.builtin_outputs[spirv::BiLayer][0], 3u);
    CHECK_EQ(m.call.builtin_outputs[spirv::BiViewportIndex][0], 2u);
}

TEST_MAIN_BEGIN
    RUN(vertices_to_memory);
    RUN(places_with_an_index);
    RUN(drawing_does_not_write);
    RUN(a_vertex_program_that_feeds_a_ring);
    RUN(a_geometry_program);
    RUN(points_from_a_geometry_program);
    RUN(layer_viewport_and_size_of_a_point);
TEST_MAIN_END
