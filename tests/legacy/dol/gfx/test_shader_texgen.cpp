// Generated texture coordinates: each kind of source and of matrix, the second transform, emboss and the ramps made of a lit colour.
#include "test_shader_kit.hpp"

#include <algorithm>
#include <limits>

using namespace kit;

namespace {

using Double3 = std::array<double, 3>;
double real(uint32_t b) { return double(number(b)); }
uint32_t word(uint32_t projected, uint32_t three, uint32_t type, uint32_t source, uint32_t emboss_source = 0, uint32_t emboss_light = 0) {
    return projected << 1 | three << 2 | type << 4 | source << 7 | emboss_source << 12 | emboss_light << 15;
}
Double3 unit(const Double3& v) {
    const double length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    return length > 0 ? Double3{v[0] / length, v[1] / length, v[2] / length} : Double3{};
}
// Three rows of a memory of four numbers a row, times (x, y, z, 1)
Double3 through(const std::array<uint32_t, 0x100>& memory, uint32_t row, const Double3& v) {
    Double3 out{};
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t* const m = &memory[4 * ((row + i) & 63)];
        out[i] = real(m[0]) * v[0] + real(m[1]) * v[1] + real(m[2]) * v[2] + real(m[3]);
    }
    return out;
}
uint32_t matrix_row(const Vertex& v, uint32_t n) { return (n < 3 ? v.matrices >> 8 * (n + 1) : n < 7 ? v.matrices_more[0] >> 8 * (n - 3) : v.matrices_more[1]) & 63; }

Double3 regular(const State& s, const Vertex& v, uint32_t n) {
    const uint32_t control = s.xf[0x40 + n], source = control >> 7 & 31;
    Double3 from{0, 0, 1};
    const auto take = [&](const float (&f)[3]) { from = {double(f[0]), double(f[1]), control & 4 ? double(f[2]) : 1.0}; };
    if (source == 0) take(v.position);
    if (source == 1) take(v.normal);
    if (source == 3) take(v.binormal);
    if (source == 4) take(v.tangent);
    if (source >= 5 && source < 13) from = {double(v.texture[source - 5][0]), double(v.texture[source - 5][1]), 1};
    Double3 at = through(s.position_matrices, matrix_row(v, n), from);
    if (!(control & 2)) at[2] = 1;
    if (s.xf[0x12] & 1) at = through(s.post_matrices, s.xf[0x50 + n] & 63, s.xf[0x50 + n] & 0x100 ? unit(at) : at);
    if (at[2] == 0) at = {std::clamp(at[0] / 2, -1.0, 1.0), std::clamp(at[1] / 2, -1.0, 1.0), 0};
    return at;
}
void put_row(std::array<uint32_t, 0x100>& memory, uint32_t row, std::array<float, 4> v) { for (size_t i = 0; i < 4; ++i) memory[4 * row + i] = bits_of(v[i]); }

}  // namespace

static State random_set_up(Random& r) {
    State s = plain_state();
    for (auto* m : {&s.position_matrices, &s.post_matrices}) for (uint32_t& w : *m) w = bits_of(r.plain(2));
    xf(s, 0x103F) = 1 + r.below(8);
    s.bp[0x00] = 8;                                                 // the pixel stage may ask for more than there are
    xf(s, 0x1012) = r.below(2);
    for (uint32_t n = 0; n < 8; ++n) {
        xf(s, 0x1040 + n) = word(r.below(2), r.below(2), 0, r.below(13));
        xf(s, 0x1050 + n) = r.below(64) | r.below(2) << 8;
    }
    return s;
}
// How far a coordinate is from the reference's, relative to its size
static double distance(const Vec4& got, const Double3& want) {
    double miss = 0;
    for (size_t c = 0; c < 3; ++c) miss = std::max(miss, std::fabs(double(got[c]) - want[c]) / (1 + std::fabs(want[c])));
    return miss;
}

TEST_CASE(random_coordinates) {
    Random r(10);
    int wrong = 0;
    for (int i = 0; i < 1500; ++i) {
        State s = random_set_up(r);
        const uint32_t count = xf(s, 0x103F);
        Program program(make_vertex_shader(vertex_key(s, kEverything)));
        VertexUniforms uniforms;
        fill(s, uniforms);
        for (int k = 0; k < 3; ++k) {
            const Vertex v = random_vertex(r);
            const VertexResult got = run_vertex(program, uniforms, v);
            CHECK(got.ok);
            for (uint32_t n = 0; n < 8; ++n) {
                const Double3 want = n < count ? regular(s, v, n) : Double3{};
                if (distance(got.coordinate[n], want) < 2e-3) continue;                               // the sums go to some thousands, in singles
                if (wrong++ < 4)
                    std::printf("  coordinate %u (%05X, %03X): %g %g %g, not %g %g %g\n", n, xf(s, 0x1040 + n), xf(s, 0x1050 + n), double(got.coordinate[n][0]), double(got.coordinate[n][1]),
                                double(got.coordinate[n][2]), want[0], want[1], want[2]);
            }
        }
    }
    CHECK_EQ(wrong, 0);
}

TEST_CASE(a_q_of_nothing) {
    State s = plain_state();
    s.bp[0x00] = 1;
    xf(s, 0x103F) = 1;
    xf(s, 0x1040) = word(1, 1, 0, 0);
    put_row(s.position_matrices, 8, {4, 0, 0, 0});
    put_row(s.position_matrices, 9, {0, 1, 0, 0});
    put_row(s.position_matrices, 10, {0, 0, 0, 0});
    Vertex v{};
    v.matrices = 8 << 8;
    v.position[0] = 1, v.position[1] = -0.5f;
    VertexResult got = run_vertex(s, 0, v);
    CHECK(got.ok);
    CHECK_EQ(got.coordinate[0][0], 1.0f);                           // 4 / 2, kept within 1
    CHECK_EQ(got.coordinate[0][1], -0.25f);
    CHECK_EQ(got.coordinate[0][2], 0.0f);
    xf(s, 0x1040) = word(0, 1, 0, 0);                               // the same without a q
    got = run_vertex(s, 0, v);
    CHECK_EQ(got.coordinate[0][0], 4.0f);
    CHECK_EQ(got.coordinate[0][2], 1.0f);
}

TEST_CASE(numbers_that_are_none) {
    State s = plain_state();
    s.bp[0x00] = 1;
    xf(s, 0x103F) = 1;
    xf(s, 0x1040) = word(0, 0, 0, 5);
    Vertex v{};
    v.texture[0][0] = std::numeric_limits<float>::quiet_NaN(), v.texture[0][1] = 3;
    const VertexResult got = run_vertex(s, kHasTexture0, v);
    CHECK(got.ok);
    CHECK_EQ(got.coordinate[0][0], 1.0f);
    CHECK_EQ(got.coordinate[0][1], 3.0f);
}

// An attribute that the draw does not have is (0, 0, 1, 1), whatever the vertex holds
TEST_CASE(sources_that_are_not_there) {
    State s = plain_state();
    s.bp[0x00] = 1;
    xf(s, 0x103F) = 1;
    put_row(s.position_matrices, 0, {1, 10, 100, 1000});
    Vertex v{};
    v.position[0] = 2;
    v.normal[0] = v.binormal[0] = v.tangent[0] = 3, v.texture[6][0] = 5;
    const auto with = [&](uint32_t source, uint32_t attributes) {
        xf(s, 0x1040) = word(0, 1, 0, source);
        return run_vertex(s, attributes, v).coordinate[0][0];
    };
    CHECK_EQ(with(1, kHasNormal), 1003.0f);
    CHECK_EQ(with(1, 0), 1100.0f);
    CHECK_EQ(with(3, kHasNormal), 1100.0f);
    CHECK_EQ(with(3, kHasNormal | kHasTangents), 1003.0f);
    CHECK_EQ(with(11, kHasTexture0 << 6), 1105.0f);                 // its third number is 1
    CHECK_EQ(with(11, kHasTexture0 << 5), 1100.0f);
    CHECK_EQ(with(2, kEverything), 1100.0f);
    CHECK_EQ(with(20, kEverything), 1100.0f);
}

// Red and green of a colour, also of one that TEV does not get
TEST_CASE(ramps) {
    State s = plain_state();
    s.bp[0x00] = 2;
    xf(s, 0x103F) = 2;
    xf(s, 0x1040) = word(0, 0, 2, 0);
    xf(s, 0x1041) = word(0, 0, 3, 0);
    xf(s, 0x100C) = 0x33660000;
    xf(s, 0x100D) = 0xFF990000;
    for (const uint32_t count : {0u, 1u, 2u}) {
        xf(s, 0x1009) = count;
        const VertexResult got = run_vertex(s, 0, Vertex{});
        CHECK(got.ok);
        CHECK_NEAR(got.coordinate[0][0], 0.2, 1e-6);
        CHECK_NEAR(got.coordinate[0][1], 0.4, 1e-6);
        CHECK_NEAR(got.coordinate[1][0], 1, 1e-6);
        CHECK_NEAR(got.coordinate[1][1], 0.6, 1e-6);
        CHECK_EQ(got.coordinate[1][2], 1.0f);
        CHECK_NEAR(got.color[0][0], count > 0 ? 0.2 : 0, 1e-6);     // beyond the count: 0
        CHECK_NEAR(got.color[1][1], count > 1 ? 0.6 : 0, 1e-6);
    }
}

TEST_CASE(emboss) {
    State s = plain_state();
    s.bp[0x00] = 3;
    xf(s, 0x103F) = 3;
    xf(s, 0x1040) = word(0, 0, 0, 5);
    xf(s, 0x1041) = word(0, 0, 1, 0, 0, 2);                         // of coordinate 0, light 2
    xf(s, 0x1042) = word(0, 0, 1, 0, 2, 2);                         // of itself: nothing is there yet
    s.lights[32 + 10] = bits_of(3);
    s.lights[32 + 12] = bits_of(4);
    Vertex v{};
    v.texture[0][0] = 0.25f, v.texture[0][1] = 0.5f;
    v.binormal[0] = 1;                                              // along x: the light's direction there is 0.6
    v.tangent[2] = 0.5f;                                            // along z: 0.8, halved
    const VertexResult got = run_vertex(s, kEverything, v);
    CHECK(got.ok);
    CHECK_NEAR(got.coordinate[1][0], 0.85, 1e-6);
    CHECK_NEAR(got.coordinate[1][1], 0.9, 1e-6);
    CHECK_EQ(got.coordinate[1][2], 1.0f);
    CHECK_NEAR(got.coordinate[2][0], 0.6, 1e-6);
    CHECK_NEAR(got.coordinate[2][1], 0.4, 1e-6);
    CHECK_EQ(got.coordinate[2][2], 0.0f);
}

// Could the test above see a mistake? One bit of the coordinate's registers turned, for each that means something
TEST_CASE(every_bit_of_a_coordinate_shows) {
    Random r(16);
    const auto seen = [&](uint32_t reg, uint32_t bit) {
        int out = 0;
        for (int i = 0; i < 150; ++i) {
            const State s = random_set_up(r);
            State other = s;
            xf(other, reg) ^= 1u << bit;
            const Vertex v = random_vertex(r);
            const VertexResult got = run_vertex(other, kEverything, v);
            out += got.ok && distance(got.coordinate[0], regular(s, v, 0)) > 2e-3;
        }
        if (out < 5) std::printf("  0x%04X bit %u: seen %d times\n", reg, bit, out);
        return out;
    };
    for (const uint32_t bit : {1u, 2u, 4u, 7u, 8u, 9u, 10u}) CHECK(seen(0x1040, bit) >= 5);
    for (const uint32_t bit : {0u, 1u, 2u, 3u, 4u, 5u, 8u}) CHECK(seen(0x1050, bit) >= 5);
    CHECK(seen(0x1012, 0) >= 5);
}

TEST_MAIN_BEGIN
    RUN(random_coordinates);
    RUN(every_bit_of_a_coordinate_shows);
    RUN(a_q_of_nothing);
    RUN(numbers_that_are_none);
    RUN(sources_that_are_not_there);
    RUN(ramps);
    RUN(emboss);
TEST_MAIN_END
