// The two channels of light: numbers worked out by hand for each kind of light, and random set-ups against the description in double precision.
#include "test_shader_kit.hpp"

#include <algorithm>

using namespace kit;

namespace {

void set_light(State& s, uint32_t n, uint32_t rgba, std::array<float, 3> cosine, std::array<float, 3> distance, std::array<float, 3> position, std::array<float, 3> direction) {
    uint32_t* const l = &s.lights[16 * n];
    l[3] = rgba;
    for (size_t i = 0; i < 3; ++i) l[4 + i] = bits_of(cosine[i]), l[7 + i] = bits_of(distance[i]), l[10 + i] = bits_of(position[i]), l[13 + i] = bits_of(direction[i]);
}
struct Control { bool vertex_material = false, lit = true, vertex_ambient = false; uint32_t lights = 1, diffuse = 0, attenuation = 0; };
uint32_t word(const Control& c) {
    return uint32_t(c.vertex_material) | uint32_t(c.lit) << 1 | (c.lights & 15) << 2 | uint32_t(c.vertex_ambient) << 6 | c.diffuse << 7 | c.attenuation << 9 | c.lights >> 4 << 11;
}
int byte_of(float v) {
    const float scaled = v * 255, whole = std::nearbyint(scaled);
    return std::fabs(scaled - whole) < 1e-3f ? int(whole) : -1;
}

using Double3 = std::array<double, 3>;
double dot(const Double3& a, const Double3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Double3 unit(const Double3& v) {
    const double length = std::sqrt(dot(v, v));
    return length > 0 ? Double3{v[0] / length, v[1] / length, v[2] / length} : Double3{};
}
double divided(double a, double b) { return b != 0 ? a / b : a > 0 ? 1 : 0; }

struct Lit { std::array<int, 4> color[2]; };
Lit reference(const State& s, uint32_t attributes, const Vertex& v) {
    const auto real = [](uint32_t b) { return double(number(b)); };
    const uint32_t row = v.matrices & 63;
    Double3 view, normal;
    for (uint32_t i = 0; i < 3; ++i) {
        view[i] = real(s.position_matrices[4 * ((row + i) & 63) + 3]);
        normal[i] = 0;
        for (uint32_t c = 0; c < 3; ++c) {
            view[i] += real(s.position_matrices[4 * ((row + i) & 63) + c]) * double(v.position[c]);
            normal[i] += real(s.normal_matrices[3 * (((row & 31) + i) & 31) + c]) * double(v.normal[c]);
        }
    }
    normal = unit(normal);
    Lit out{};
    for (uint32_t channel = 0; channel < 2; ++channel) {
        std::array<int, 4> own{255, 255, 255, 255};
        const bool first = attributes & kHasColor0, second = attributes & kHasColor1;
        if (channel == 0 && (first || second)) for (size_t i = 0; i < 4; ++i) own[i] = v.color[first ? 0 : 1][i];
        if (channel == 1 && first && second) for (size_t i = 0; i < 4; ++i) own[i] = v.color[1][i];
        for (uint32_t i = 0; i < 4; ++i) {
            const uint32_t control = s.xf[(i == 3 ? 0x10 : 0x0E) + channel];
            const auto of_register = [&](uint32_t base) { return int(s.xf[base + channel] >> (24 - 8 * i) & 255); };
            const int material = control & 1 ? own[i] : of_register(0x0C);
            int amount = control & 0x40 ? own[i] : of_register(0x0A);
            if (!(control & 2)) {
                out.color[channel][i] = material;
                continue;
            }
            const uint32_t mask = (control >> 2 & 15) | (control >> 11 & 15) << 4, diffuse = control >> 7 & 3, attenuation = control >> 9 & 3;
            for (uint32_t n = 0; n < 8; ++n) {
                if (!(mask >> n & 1)) continue;
                const uint32_t* const l = &s.lights[16 * n];
                const auto three = [&](uint32_t at) { return Double3{real(l[at]), real(l[at + 1]), real(l[at + 2])}; };
                const Double3 cosine = three(4), distance = three(7), position = three(10), direction = unit(three(13));
                const Double3 way{position[0] - view[0], position[1] - view[1], position[2] - view[2]};
                Double3 to = unit(way);
                double reach = 1;
                if (attenuation == 1) {
                    const double angle = dot(normal, to) >= 0 ? std::max(0.0, dot(normal, direction)) : 0;
                    const Double3 powers{1, angle, angle * angle};
                    reach = divided(std::max(0.0, dot(cosine, powers)), dot(diffuse ? unit(distance) : distance, powers));
                } else if (attenuation == 3) {
                    const double far_away = std::sqrt(dot(way, way)), angle = std::max(0.0, dot(to, direction));
                    reach = divided(std::max(0.0, dot(cosine, {1, angle, angle * angle})), dot(distance, {1, far_away, far_away * far_away}));
                } else if (dot(way, way) == 0) to = normal;
                double slope = diffuse ? dot(to, normal) : 1;
                if (diffuse > 1) slope = std::max(0.0, slope);
                amount += int(std::nearbyint(std::clamp(reach * slope * double(l[3] >> (24 - 8 * i) & 255), -16777216.0, 16777216.0)));
            }
            amount = std::clamp(amount, 0, 255);
            out.color[channel][i] = material * (amount + amount / 128) / 256;
        }
    }
    return out;
}

// A vertex in the origin that looks along z, material white, ambient black, one light
struct Bench {
    State s = plain_state();
    Vertex v{};
    Bench() {
        v.normal[2] = 1;
        xf(s, 0x100C) = xf(s, 0x100D) = 0xFFFFFFFF;
        xf(s, 0x100E) = 2;
    }
    int red(const Control& c) {
        xf(s, 0x100E) = word(c);
        const VertexResult r = run_vertex(s, kHasNormal, v);
        CHECK(r.ok);
        return byte_of(r.color[0][0]);
    }
};

}  // namespace

TEST_CASE(diffuse_light) {
    Bench b;
    set_light(b.s, 0, 0x80000000, {1, 0, 0}, {1, 0, 0}, {0, 0, 10}, {0, 0, 1});      // straight above
    CHECK_EQ(b.red({.diffuse = 0}), 128);                           // 255 * (128 + 1) / 256
    CHECK_EQ(b.red({.diffuse = 2}), 128);
    set_light(b.s, 0, 0x80000000, {1, 0, 0}, {1, 0, 0}, {0, 3, 4}, {0, 0, 1});
    CHECK_EQ(b.red({.diffuse = 2}), 255 * 102 >> 8);                // cosine 0.8
    set_light(b.s, 0, 0x80000000, {1, 0, 0}, {1, 0, 0}, {0, 0, -10}, {0, 0, 1});     // from behind
    CHECK_EQ(b.red({.diffuse = 0}), 128);
    CHECK_EQ(b.red({.diffuse = 2}), 0);
    xf(b.s, 0x100A) = 0xC0000000;                                   // with a sign it takes light away
    CHECK_EQ(b.red({.diffuse = 2}), 255 * 193 >> 8);
    CHECK_EQ(b.red({.diffuse = 1}), 255 * 64 >> 8);
    set_light(b.s, 0, 0x80000000, {1, 0, 0}, {1, 0, 0}, {0, 0, 0}, {0, 0, 1});       // the light in the vertex counts as straight above
    xf(b.s, 0x100A) = 0;
    CHECK_EQ(b.red({.diffuse = 1}), 128);
    CHECK_EQ(b.red({.lights = 0}), 0);
    CHECK_EQ(b.red({.lit = false}), 255);
}

TEST_CASE(a_spot) {
    Bench b;
    // Half of it at an angle of 60 degrees to its axis, and a quarter at a distance of 2: cosine^1, 1 / (0 + 0 d + 1 d^2)
    set_light(b.s, 0, 0xFF000000, {0, 1, 0}, {0, 0, 1}, {0, 0, 2}, {0, 0.8660254f, 0.5f});
    CHECK_EQ(b.red({.attenuation = 3}), 255 * 32 >> 8);             // 31.875
    set_light(b.s, 0, 0xFF000000, {0, 1, 0}, {1, 0, 0}, {0, 0, 2}, {0, 0, -5});      // it shines away from here
    CHECK_EQ(b.red({.attenuation = 3}), 0);
    set_light(b.s, 0, 0xFF000000, {0, 1, 0}, {0, 0, 0}, {0, 0, 2}, {0, 0, 5});       // divided by 0: the console has 1
    CHECK_EQ(b.red({.attenuation = 3}), 255);
}

TEST_CASE(a_highlight) {
    Bench b;
    // Specular: position is where the light comes from, direction the half vector. (N . H)^2 / 1
    set_light(b.s, 0, 0xFF000000, {0, 0, 1}, {1, 0, 0}, {0, 0, 1000}, {0, 0.6f, 0.8f});
    CHECK_EQ(b.red({.attenuation = 1}), 255 * 164 >> 8);            // 163.2 -> 163, stretched to 164
    set_light(b.s, 0, 0xFF000000, {0, 0, 1}, {1, 0, 0}, {0, 0, -1000}, {0, 0.6f, 0.8f});
    CHECK_EQ(b.red({.attenuation = 1}), 0);                         // from behind
}

TEST_CASE(colours_that_are_not_there) {
    State s = plain_state();
    xf(s, 0x1009) = 2;
    xf(s, 0x100E) = xf(s, 0x100F) = xf(s, 0x1010) = xf(s, 0x1011) = 1;               // the vertex's colour, without light
    Vertex v{};
    for (size_t i = 0; i < 4; ++i) v.color[0][i] = uint8_t(10 + i), v.color[1][i] = uint8_t(20 + i);
    const auto colors = [&](uint32_t attributes) {
        const VertexResult r = run_vertex(s, attributes, v);
        return byte_of(r.color[0][0]) * 1000 + byte_of(r.color[1][0]);
    };
    CHECK_EQ(colors(kHasColor0 | kHasColor1), 10020);
    CHECK_EQ(colors(kHasColor0), 10255);
    CHECK_EQ(colors(kHasColor1), 20255);                            // the second one alone counts as the first
    CHECK_EQ(colors(0), 255255);
    xf(s, 0x1009) = 1;
    CHECK_EQ(colors(kHasColor0 | kHasColor1), 10000);
}

static State random_set_up(Random& r) {
    State s = plain_state();
    for (auto* m : {&s.position_matrices[0], &s.normal_matrices[0]})
        for (uint32_t n = 0; n < (m == &s.position_matrices[0] ? 256u : 96u); ++n) m[n] = bits_of(r.plain(2));
    for (uint32_t n = 0; n < 8; ++n) {
        const auto three = [&](float limit) { return std::array<float, 3>{r.plain(limit), r.plain(limit), r.plain(limit)}; };
        set_light(s, n, r.next() << 8 | r.next() >> 24, three(1), three(1), three(50), three(1));
    }
    xf(s, 0x1009) = 2;
    for (uint32_t n = 0x100A; n < 0x100E; ++n) xf(s, n) = r.next() << 8 ^ r.next();
    for (uint32_t n = 0x100E; n < 0x1012; ++n) {
        xf(s, n) = r.next() & 0x7FFF;
        if (r.chance(60)) put(xf(s, n), 1, 1, 1);
    }
    return s;
}

TEST_CASE(random_light) {
    Random r(9);
    int exact = 0, close = 0, off = 0;
    for (int i = 0; i < 1500; ++i) {
        const State s = random_set_up(r);
        const uint32_t attributes = kHasNormal | (r.below(4) << 2);
        Program program(make_vertex_shader(vertex_key(s, attributes)));
        VertexUniforms uniforms;
        fill(s, uniforms);
        for (int k = 0; k < 3; ++k) {
            const Vertex v = random_vertex(r);
            const VertexResult got = run_vertex(program, uniforms, v);
            CHECK(got.ok);
            const Lit want = reference(s, attributes, v);
            for (size_t c = 0; c < 2; ++c)
                for (size_t p = 0; p < 4; ++p) {
                    const int have = byte_of(got.color[c][p]), miss = have < 0 ? 999 : std::abs(have - want.color[c][p]);
                    ++(miss == 0 ? exact : miss <= 2 ? close : off);
                    if (miss > 2 && off < 5) std::printf("  channel %zu.%zu: %d, not %d; control %04X\n", c, p, have, want.color[c][p], s.xf[(p == 3 ? 0x10 : 0x0E) + c]);
                }
        }
    }
    // Singles against doubles: a share that lies on a half rounds either way, and next to a division by 0 a last bit is worth everything
    std::printf("  %d the same, %d within two steps, %d further off\n", exact, close, off);
    CHECK(exact > 98 * (exact + close + off) / 100);
    CHECK(off * 500 <= exact + close + off);
}

// Could the test above see a mistake? A shader made with one bit of the channel's register turned has to differ from the reference, for each of the bits.
TEST_CASE(every_bit_of_a_channel_shows) {
    Random r(15);
    for (uint32_t bit = 0; bit < 15; ++bit) {
        int seen = 0;
        for (int i = 0; i < 150; ++i) {
            const State s = random_set_up(r);
            State other = s;
            xf(other, 0x100E) ^= 1u << bit;
            const Vertex v = random_vertex(r);
            const VertexResult got = run_vertex(other, kHasNormal | kHasColor0, v);
            const Lit want = reference(s, kHasNormal | kHasColor0, v);
            bool differs = false;
            for (size_t p = 0; p < 3; ++p) differs |= std::abs(byte_of(got.color[0][p]) - want.color[0][p]) > 2;
            seen += got.ok && differs;
        }
        CHECK(seen >= 5);
        if (seen < 5) std::printf("  bit %u: seen %d times\n", bit, seen);
    }
}

TEST_MAIN_BEGIN
    RUN(diffuse_light);
    RUN(a_spot);
    RUN(a_highlight);
    RUN(colours_that_are_not_there);
    RUN(random_light);
    RUN(every_bit_of_a_channel_shows);
TEST_MAIN_END
