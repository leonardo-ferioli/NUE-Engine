// Where a vertex lands: matrices by the vertex's index, both projections, the viewport with its mirrors and offsets, and the depth; all the way to pixels of the frame
// buffer, with the arithmetic of a host's viewport in between.
#include "test_shader_kit.hpp"

#include <algorithm>

using namespace kit;

namespace {

struct Place { double x, y, z; };                                   // pixels of the frame buffer, and 24-bit depth
double real(const State& s, uint32_t address) { return double(number(s.xf[address - 0x1000])); }

// As the console: view, projection, division, viewport; then what the scissor's offset takes off
Place on_the_console(const State& s, const Vertex& v, double& w) {
    double view[3];
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t* const m = &s.position_matrices[4 * (((v.matrices & 63) + i) & 63)];
        view[i] = double(number(m[0])) * double(v.position[0]) + double(number(m[1])) * double(v.position[1]) + double(number(m[2])) * double(v.position[2]) + double(number(m[3]));
    }
    const bool orthographic = s.xf[0x26] & 1;
    w = orthographic ? 1 : -view[2];
    const double other = orthographic ? 1 : view[2];
    const double x = real(s, 0x1020) * view[0] + real(s, 0x1021) * other, y = real(s, 0x1022) * view[1] + real(s, 0x1023) * other, z = real(s, 0x1024) * view[2] + real(s, 0x1025);
    const uint32_t offset = s.bp[0x59];
    return {x / w * real(s, 0x101A) + real(s, 0x101D) - double(2 * (offset & 511)), y / w * real(s, 0x101B) + real(s, 0x101E) - double(2 * (offset >> 10 & 511)),
            z / w * real(s, 0x101C) + real(s, 0x101F)};
}
// As a host does with the shader's result
Place on_the_host(const State& s, const Vec4& p) {
    const nue::d3d11x::Viewport port = host_viewport(s);
    const double w = double(p[3]), x = double(p[0]) / w, y = double(p[1]) / w, z = double(p[2]) / w;
    return {double(port.x) + (x + 1) / 2 * double(port.width), double(port.y) + (1 - y) / 2 * double(port.height),
            (double(port.min_depth) + z * (double(port.max_depth) - double(port.min_depth))) * 16777216.0};
}

}  // namespace

TEST_CASE(random_views) {
    Random r(11);
    int wrong = 0;
    for (int i = 0; i < 2000; ++i) {
        State s = plain_state();
        for (uint32_t& w : s.position_matrices) w = bits_of(r.plain(2));
        const bool orthographic = r.chance(40);
        xf(s, 0x1026) = orthographic;
        xf(s, 0x1020) = bits_of(r.real(0.2f, 3) * (r.chance(20) ? -1.0f : 1.0f));
        xf(s, 0x1021) = bits_of(r.plain(0.5f));
        xf(s, 0x1022) = bits_of(r.real(0.2f, 3));
        xf(s, 0x1023) = bits_of(r.plain(0.5f));
        const float near_plane = r.real(0.1f, 2), far_plane = near_plane + r.real(5, 200);
        xf(s, 0x1024) = bits_of(orthographic ? -1 / (far_plane - near_plane) : -near_plane / (far_plane - near_plane));
        xf(s, 0x1025) = bits_of(orthographic ? -far_plane / (far_plane - near_plane) : -near_plane * far_plane / (far_plane - near_plane));
        xf(s, 0x101A) = bits_of(r.real(20, 340) * (r.chance(20) ? -1.0f : 1.0f));
        xf(s, 0x101B) = bits_of(r.real(20, 280) * (r.chance(20) ? 1.0f : -1.0f));
        xf(s, 0x101D) = bits_of(r.real(342, 900));
        xf(s, 0x101E) = bits_of(r.real(342, 800));
        const float first = r.chance(50) ? 0 : r.real(0, 8e6f), last = r.chance(50) ? 16777215 : r.real(9e6f, 16777215);
        const bool turned = r.chance(20);                           // the far plane in front
        xf(s, 0x101C) = bits_of(turned ? first - last : last - first);
        xf(s, 0x101F) = bits_of(turned ? first : last);
        s.bp[0x59] = (160 + r.below(100)) | (160 + r.below(100)) << 10;
        Program program(make_vertex_shader(vertex_key(s, 0)));
        VertexUniforms uniforms;
        fill(s, uniforms);
        for (int k = 0; k < 3; ++k) {
            const Vertex v = random_vertex(r);
            double w;
            const Place want = on_the_console(s, v, w);
            if (!orthographic && std::fabs(w) < 5) continue;         // singles lose too much there
            const VertexResult result = run_vertex(program, uniforms, v);
            CHECK(result.ok);
            const Place got = on_the_host(s, result.position);
            // A host looks at the middle of a pixel, the console a twelfth further: the picture is that much further left and up
            const double size = 1 + std::fabs(want.x) + std::fabs(want.y), depth_size = 16777216.0 + std::fabs(want.z);
            const bool right = std::fabs(got.x - (want.x - 1.0 / 12)) < 1e-4 * size && std::fabs(got.y - (want.y - 1.0 / 12)) < 1e-4 * size && std::fabs(got.z - want.z) < 1e-5 * depth_size;
            if (!right && wrong++ < 4) std::printf("  %g %g %g, not %g %g %g (w %g)\n", got.x, got.y, got.z, want.x, want.y, want.z, w);
        }
    }
    CHECK_EQ(wrong, 0);
}

// The numbers a game's library makes for 640 x 480 and a field of 90 degrees
TEST_CASE(a_view_by_hand) {
    State s = plain_state();
    xf(s, 0x1026) = 0;
    xf(s, 0x1020) = xf(s, 0x1022) = bits_of(1);
    const float near_plane = 1, far_plane = 3;
    xf(s, 0x1024) = bits_of(-near_plane / (far_plane - near_plane));
    xf(s, 0x1025) = bits_of(-near_plane * far_plane / (far_plane - near_plane));
    const nue::d3d11x::Viewport port = host_viewport(s);
    CHECK_EQ(port.x, 0.0f);
    CHECK_EQ(port.y, 0.0f);
    CHECK_EQ(port.width, 640.0f);
    CHECK_EQ(port.height, 480.0f);
    CHECK_EQ(port.min_depth, 0.0f);
    CHECK_EQ(port.max_depth, 16777215.0f / 16777216.0f);
    const auto at = [&](float x, float y, float z) {
        Vertex v{};
        v.position[0] = x, v.position[1] = y, v.position[2] = z;
        const VertexResult got = run_vertex(s, 0, v);
        CHECK(got.ok);
        CHECK(got.position[2] >= 0 && got.position[2] <= got.position[3]);       // not clipped
        return on_the_host(s, got.position);
    };
    Place p = at(0, 0, -1);
    CHECK_NEAR(p.x, 320 - 1.0 / 12, 1e-4);
    CHECK_NEAR(p.y, 240 - 1.0 / 12, 1e-4);
    CHECK_NEAR(p.z, 0, 2.5);
    p = at(1.5f, 1.5f, -3);                                         // half way to the right and to the top
    CHECK_NEAR(p.x, 480 - 1.0 / 12, 1e-4);
    CHECK_NEAR(p.y, 120 - 1.0 / 12, 1e-4);
    CHECK_NEAR(p.z, 16777215, 2.5);
}

// A range that the depth buffer does not have: games move the range to draw decals in front
TEST_CASE(a_depth_range_that_is_moved) {
    State s = plain_state();
    xf(s, 0x101C) = bits_of(16777215);
    xf(s, 0x101F) = bits_of(16777215 - 1000);
    Vertex v{};
    v.position[2] = -0.5f;
    const VertexResult got = run_vertex(s, 0, v);
    CHECK(got.ok);
    CHECK_NEAR(on_the_host(s, got.position).z, 16777215 * 0.5 - 1000, 4);
}

TEST_CASE(the_layout_names_what_the_shader_reads) {
    State s = plain_state();
    xf(s, 0x1009) = 2;
    xf(s, 0x103F) = 8;
    s.bp[0x00] = 8;
    for (uint32_t n = 0x100E; n < 0x1012; ++n) xf(s, n) = 1 | 1 << 1 | 1 << 2 | 2 << 7;
    xf(s, 0x1040) = 0 << 7, xf(s, 0x1041) = 1 << 7, xf(s, 0x1042) = 3 << 7, xf(s, 0x1043) = 4 << 7;
    for (uint32_t n = 4; n < 8; ++n) xf(s, 0x1040 + n) = (n + 5) << 7;               // coordinates 4 to 7
    const TranslatedShader shader = make_vertex_shader(vertex_key(s, kEverything));
    std::set<uint32_t> listed;
    for (const auto& i : shader.inputs) {
        CHECK(listed.insert(i.location).second);
        const auto layout = vertex_layout();
        const auto a = std::find_if(layout.begin(), layout.end(), [&](const nue::d3d11x::Attribute& e) { return e.location == i.location; });
        CHECK(a != layout.end());
        if (a == layout.end()) continue;
        CHECK_EQ(i.component_type == 1, uint32_t(a->format) == 42 || uint32_t(a->format) == 17);
        CHECK(a->offset < sizeof(Vertex));
    }
    CHECK(listed == (std::set<uint32_t>{0, 1, 2, 3, 4, 5, 6, 7, 12, 13, 14, 15}));
    CHECK(listed == locations(shader.spirv, nue::legacy::spirv::Input));
    CHECK(!make_vertex_shader(vertex_key(plain_state(), 0)).inputs.empty());
}

TEST_MAIN_BEGIN
    RUN(random_views);
    RUN(a_view_by_hand);
    RUN(a_depth_range_that_is_moved);
    RUN(the_layout_names_what_the_shader_reads);
TEST_MAIN_END
