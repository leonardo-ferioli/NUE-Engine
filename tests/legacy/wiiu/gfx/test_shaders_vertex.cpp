// Vertex programs: attributes of every format from the bytes that the game wrote, the numbers in R0, uniform blocks read as buffers, position, size of a point, clipping distances.
#include "test_shaders_kit.hpp"

#include <algorithm>
#include <cmath>

using namespace shaders_kit;
using latte::AttribStream;

static constexpr uint32_t kXyzw = 0x00010203;

// One vertex program that hands R1 on, with one attribute in it.
static ShaderKey one_attribute(const AttribStream& a) {
    Program p;
    p.flow(CALL_FS).export_position(1).export_parameter(0, 1);
    ShaderKey k = vertex_key(p);
    k.semantics[0] = a.location;
    k.outputs[0] = 1;
    std::string error;
    CHECK(latte::read_fetch_shader(latte::make_fetch_shader({&a, 1}), k.fetch, &error));
    CHECK_STR(error.c_str(), "");
    return k;
}

// Numbers of few bits, from their description.
static float small_float(uint32_t v, uint32_t mantissa) {
    const uint32_t exponent = v >> mantissa & 31, rest = v & ((1u << mantissa) - 1);
    const float whole = float(1u << mantissa), size = exponent ? std::ldexp(1 + float(rest) / whole, int(exponent) - 15) : std::ldexp(float(rest) / whole, -14);
    return v >> (mantissa + 5) & 1 ? -size : size;
}
static uint32_t reference(uint32_t v, uint32_t width, uint32_t flags, bool is_float) {
    if (is_float) return width == 32 ? v : bits(small_float(v, width == 16 ? 10 : width - 5));
    const bool is_signed = flags & 0x200;
    const int64_t whole = is_signed && (v >> (width - 1) & 1) ? int64_t(v) - (int64_t(1) << width) : int64_t(v);
    if (flags & 0x100) return uint32_t(whole);
    if (flags & 0x800) return bits(float(whole));
    if (width == 32) return v;
    if (is_signed) return bits(std::max(float(whole) / float((1u << (width - 1)) - 1), -1.0f));
    return bits(float(whole) / float((1u << width) - 1));
}

TEST_CASE(every_attribute_format) {
    static constexpr struct { uint8_t endian, widths[4]; bool is_float; } kTypes[] = {
        {0, {8}, false},      {0, {4, 4}, false},         {1, {16}, false},     {1, {16}, true},     {0, {8, 8}, false},          {2, {32}, false},         {2, {32}, true},
        {1, {16, 16}, false}, {1, {16, 16}, true},        {2, {11, 11, 10}, true}, {0, {8, 8, 8, 8}, false}, {2, {10, 10, 10, 2}, false}, {2, {32, 32}, false},     {2, {32, 32}, true},
        {1, {16, 16, 16, 16}, false}, {1, {16, 16, 16, 16}, true}, {2, {32, 32, 32}, false}, {2, {32, 32, 32}, true}, {2, {32, 32, 32, 32}, false}, {2, {32, 32, 32, 32}, true},
    };
    static constexpr uint32_t kWords[][4] = {{0xC0492EDB, 0x3E1C5A7B, 0x42F6E979, 0xBF000123}, {0x80808080, 0x80008000, 0x7FFF7FFF, 0x00010001}, {0, 0, 0, 0}};
    for (uint32_t type = 0; type < std::size(kTypes); ++type) {
        for (const uint32_t flags : {0u, 0x200u, 0x100u, 0x300u, 0x800u, 0xA00u}) {
            const auto& t = kTypes[type];
            if (t.is_float && flags && flags != 0x800) continue;
            for (const uint32_t offset : {0u, 4u}) {
                Machine m(one_attribute({3, 5, offset, type | flags, 0, 0, kXyzw, 3}));
                if (!m.ready) return;
                for (const auto& words : kWords) {
                    std::vector<uint8_t> memory(offset);
                    for (uint32_t at = 0; at < 16; ++at) {
                        const uint32_t from = t.endian == 2 ? at ^ 3 : t.endian == 1 ? at ^ 1 : at;
                        memory.push_back(uint8_t(words[from / 4] >> from % 4 * 8));
                    }
                    feed(m.program, m.call, {{5, memory}});
                    m.run();
                    uint32_t at = 0;
                    for (uint32_t n = 0; n < 4; ++n) {
                        uint32_t expected = n < 3 ? 0 : (flags & 0x100) && !t.is_float ? 1 : bits(1);
                        if (const uint32_t width = t.widths[n]) {
                            expected = reference(uint32_t((uint64_t(words[at / 32]) >> at % 32) & ((1ull << width) - 1)), width, flags, t.is_float);
                            at += width;
                        }
                        const bool same = m.word(0, n) == expected || std::fabs(m.number(0, n) - number(expected)) <= std::fabs(number(expected)) * 1e-6f;
                        CHECK(same);
                        if (!same) std::printf("  type %02X flags %03X component %u: %08X, not %08X\n", type, flags, n, m.word(0, n), expected);
                    }
                }
            }
        }
    }
}

TEST_CASE(attributes_at_odd_places) {
    // Two floats at byte 2: the layout asks for four halves. Two bytes at byte 1; four floats at byte 6 would need eight parts, which no layout has.
    Machine m(one_attribute({0, 0, 2, 0x0D, 0, 0, kXyzw, 3}));
    std::vector<uint8_t> memory(2);
    put_be(memory, bits(1.25f)); put_be(memory, bits(-7.0f));
    feed(m.program, m.call, {{0, memory}});
    m.run();
    CHECK_NEAR(m.number(0, 0), 1.25, 0);
    CHECK_NEAR(m.number(0, 1), -7, 0);
    Machine n(one_attribute({0, 0, 1, 0x04, 0, 0, kXyzw, 3}));
    feed(n.program, n.call, {{0, {9, 255, 51}}});
    n.run();
    CHECK_NEAR(n.number(0, 0), 1, 0);
    CHECK_NEAR(n.number(0, 1), 0.2, 1e-7);
    refused(one_attribute({0, 0, 6, 0x13, 0, 0, kXyzw, 3}), "byte 6");
}

TEST_CASE(attributes_find_their_registers) {
    // By the semantic, in whatever order they come; one that the program does not want is left out; the mask chooses components.
    Program p;
    p.flow(CALL_FS).export_position(1).export_parameter(0, 1, 3);
    ShaderKey k = vertex_key(p);
    k.semantics[0] = 7; k.semantics[2] = 4; k.semantics[1] = 9;
    const std::vector<AttribStream> streams = {{4, 1, 0, 0x06, 1, 1, 0x00040405, 3}, {8, 0, 0, 0x13, 0, 0, kXyzw, 3}, {7, 0, 4, 0x0D, 0, 0, 0x01000405, 3}, {9, 0, 0, 0x06, 0, 0, 0x00000000, 3}};
    CHECK(latte::read_fetch_shader(latte::make_fetch_shader(streams), k.fetch, nullptr));
    Machine m(k);
    CHECK_EQ(m.program.attributes.size(), size_t(3));
    CHECK(m.program.attributes[0].per_instance);
    CHECK_EQ(m.program.attributes[0].step, 1u);
    CHECK(!m.program.attributes[1].per_instance);
    std::vector<uint8_t> vertex, instance;
    for (const float v : {1.0f, 2.0f, 3.0f}) put_be(vertex, bits(v));
    put_be(instance, bits(8));
    feed(m.program, m.call, {{0, vertex}, {1, instance}});
    m.run();
    static constexpr float kExpected[3][4] = {{3, 2, 0, 1}, {1, 1, 1, 1}, {8, 0, 0, 1}};
    for (uint32_t parameter = 0; parameter < 3; ++parameter) for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(parameter, n), kExpected[parameter][n], 0);
}

TEST_CASE(numbers_of_vertex_and_instance) {
    Program p;
    p.export_position(0).export_parameter(0, 0);
    ShaderKey k = vertex_key(p);
    k.step_rates = {2, 3};
    k.outputs[0] = 1;
    for (const bool own : {false, true}) {
        d3d11x::TranslateOptions options;
        options.draw_parameters = own;
        Machine m(k, options);
        CHECK(m.program.shader.uses_vertex_id && m.program.shader.uses_instance_id);
        m.layer.base_vertex = own ? 0xBAD : 100;
        m.layer.first_instance = own ? 0xBAD : 10;
        m.call.builtins[spirv::BiVertexIndex] = {107, 0, 0, 0};
        m.call.builtins[spirv::BiInstanceIndex] = {17, 0, 0, 0};
        m.call.builtins[spirv::BiBaseVertex] = {100, 0, 0, 0};
        m.call.builtins[spirv::BiBaseInstance] = {10, 0, 0, 0};
        m.run();
        static constexpr uint32_t kExpected[4] = {7, 3, 2, 7};
        for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(m.word(0, n), kExpected[n]);
    }
}

TEST_CASE(blocks_read_as_buffers) {
    Program p;
    Vtx a;                                                                             // four floats of the element that R1.y says
    a.buffer = 128 + 6; a.source = 1; a.source_channel = 1; a.target = 2; a.format = 35;
    Vtx b = a;                                                                         // (in the forms that wait for an answer) two whole numbers from its middle on, the bytes turned
    b.format = 29; b.number = 1; b.offset = 8; b.endian = 2; b.target = 3;
    Vtx f = a;                                                                         // the format of the buffer: four words
    f.format_of_buffer = true; f.format = 1; f.select = {3, 2, 5, 4}; f.target = 4;
    p.alu({{mov(y(1), r(0, 0))}}).vtx({a}, VTX_TC).vtx({b}, 28).vtx({f}, 29).export_position(2).export_parameter(0, 2, 3);
    Machine m(vertex_key(p));
    std::vector<uint32_t>& words = m.blocks[6];
    for (uint32_t n = 0; n < 16384; ++n) words.push_back(0x01000000 + n);
    for (const uint32_t element : {0u, 5u, 4095u, 4096u, 0xFFFFFFFFu}) {
        m.call.builtins[spirv::BiVertexIndex] = {element, 0, 0, 0};
        m.run();
        const bool inside = element < 4096;
        const auto at = [&](uint32_t n) { return inside ? 0x01000000 + element * 4 + n : 0; };
        const auto turned = [&](uint32_t n) { const uint32_t v = at(n); return v << 24 | (v << 8 & 0xFF0000) | (v >> 8 & 0xFF00) | v >> 24; };
        for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(m.word(0, n), at(n));
        CHECK_EQ(m.word(1, 0), turned(2));
        CHECK_EQ(m.word(1, 1), turned(3));
        CHECK_EQ(m.word(1, 3), 1u);
        CHECK_EQ(m.word(2, 0), at(3));
        CHECK_EQ(m.word(2, 1), at(2));
        CHECK_EQ(m.word(2, 2), bits(1));
        CHECK_EQ(m.word(2, 3), 0u);
    }
    Vtx away;
    away.buffer = 160;
    refused(vertex_key(Program().vtx({away}).export_position(0)), "buffer 160");
}

TEST_CASE(clip_space) {
    Program p;
    p.alu({{mov(x(1), lit(1.0f)), mov(y(1), lit(2.0f)), mov(z(1), lit(-3.0f)), mov(w(1), lit(4.0f))}}).export_position(1);
    ShaderKey k = vertex_key(p);
    Machine direct(k);
    direct.run();
    CHECK_NEAR(direct.call.position[2], -3, 0);
    k.clip_control = 0;                                                                // -w to w, as OpenGL
    Machine half_range(k);
    half_range.run();
    CHECK_NEAR(half_range.call.position[0], 1, 0);
    CHECK_NEAR(half_range.call.position[1], 2, 0);
    CHECK_NEAR(half_range.call.position[2], 0.5, 0);
    CHECK_NEAR(half_range.call.position[3], 4, 0);
}

TEST_CASE(point_size_and_distances) {
    Program p;
    p.alu({{mov(x(1), lit(12.0f)), mov(y(1), lit(0.5f)), mov(z(1), lit(-0.5f)), mov(w(1), lit(3.0f))}, {mov(x(2), lit(-1.0f)), mov(y(2), lit(-2.0f))}});
    p.export_position(0).export_position(1, 61, 2).export_position(2, 63);             // sizes and flags, distances 0 to 3, distances 4 to 7
    ShaderKey k = vertex_key(p);
    k.primitive = 1;
    k.output_control = 1u << 16 | 1u << 21 | 1u << 22 | 1u << 23 | 0b00100011 | 0b00010000 << 8;
    Machine m(k);
    m.layer.pixel_scale[0] = m.layer.pixel_scale[1] = 0.5f;                            // twice as many pixels: twice the size
    m.run();
    CHECK_NEAR(m.call.point_size, 24, 0);
    CHECK_EQ(m.call.clip_distance.size(), size_t(3));
    if (m.call.clip_distance.size() == 3) {
        CHECK_NEAR(m.call.clip_distance[0], -1, 0);
        CHECK_NEAR(m.call.clip_distance[1], -2, 0);
        CHECK_NEAR(m.call.clip_distance[2], -2, 0);
    }
    CHECK_NEAR(number(m.call.builtin_outputs[spirv::BiCullDistance][0]), -1, 0);
    // Without a size of its own a point has the one that the state says; without points nothing is written.
    k.output_control = 0;
    Machine n(k);
    n.layer.point_size = 5;
    n.run();
    CHECK_NEAR(n.call.point_size, 5, 0);
    CHECK(n.call.clip_distance.empty());
}

TEST_CASE(not_translated) {
    Program p;
    p.export_position(1, 60, 2);
    ShaderKey k = vertex_key(p);
    k.output_control = 1u << 21 | 1u << 18;
    refused(k, "layer");
    k.output_control = 1u << 20;
    refused(k, "VTX_KILL_FLAG");
    refused(vertex_key(Program().memory(0x25, 0, 1).export_position(1)), "MEM_REDUCTION");
    refused(vertex_key(Program().export_pixel(0, 1)), "pixel");
    Vtx semantic;
    semantic.op = 1; semantic.buffer = 160;
    refused(vertex_key(Program().vtx({semantic}).export_position(1)), "VTX_SEMANTIC");
}

TEST_MAIN_BEGIN
    RUN(every_attribute_format);
    RUN(attributes_at_odd_places);
    RUN(attributes_find_their_registers);
    RUN(numbers_of_vertex_and_instance);
    RUN(blocks_read_as_buffers);
    RUN(clip_space);
    RUN(point_size_and_distances);
    RUN(not_translated);
TEST_MAIN_END
