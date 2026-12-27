// What is between the corners: with one w a straight mean on the target, with several the perspective. The expected values are worked out here from the positions, in another way than the device does.
#include "software_support.hpp"

#include <algorithm>

using namespace raster_test;

// A program that shows one lane of an input on an r16 target, so that a value from 0 to 1 is seen in 65535 steps.
static Program shows_lane(Canvas& c, Source source, unsigned lane) {
    ProgramBuilder b;
    auto v = source == Source::texcoord ? b.texcoord() : source == Source::extra ? b.extra() : source == Source::color1 ? b.color1() : source == Source::position ? b.position() : b.color0();
    b.output(ProgramBuilder::swizzle(v, lane, lane, lane, lane));
    return c.program(b, "one lane");
}
static int step_at(Canvas& c, uint32_t x, uint32_t y) {
    const std::vector<uint8_t> all = c.bytes(c.color, Format::r16);
    const uint8_t* p = all.data() + (size_t(y) * c.width + x) * 2;
    return p[0] | p[1] << 8;
}

TEST_CASE(affine_and_perspective_by_hand) {
    // s goes from 0 at the left to 1 at the right. In the middle, with one w: 1/2. With w = 1 at the left and 4 at the right: (1/2 * 1/4) / (1/2 * 1 + 1/2 * 1/4) = 1/5.
    for (bool perspective : {false, true}) {
        Canvas c(5, 5);
        ProgramBuilder b;
        b.output(ProgramBuilder::red(b.texcoord()));
        DrawDesc d;
        d.program = c.program(b, "s");
        std::vector<Vertex> v = c.rectangle(0, 0, 5, 5);
        for (Vertex& each : v) {
            const float w = perspective && each.s == 1 ? 4.0f : 1.0f;
            each.x *= w, each.y *= w, each.w = w;
        }
        c.draw(d, v);
        for (uint32_t y = 0; y < 5; ++y) CHECK_EQ(c.pixel(2, y).r, perspective ? 51 : 128);           // 255 / 5; 127.5 goes up
        for (uint32_t x = 0; x < 5; ++x) {
            const double f = (x + 0.5) / 5, s = perspective ? f / 4 / (1 - f + f / 4) : f;
            CHECK_NEAR(c.pixel(x, 1).r, s * 255, 0.501);
        }
    }
}

// The weights of three corners in clip space at a place of the picture, by Cramer's rule: p = k * (a A + b B + c C) for the columns (x, y, w), whatever the signs of w.
static double solved(const Vertex (&v)[3], const double (&values)[3], double x, double y) {
    auto determinant = [](const double (&m)[3][3]) {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    };
    double sum = 0, all = 0;
    for (int n = 0; n < 3; ++n) {
        double m[3][3];
        for (int column = 0; column < 3; ++column) {
            m[0][column] = column == n ? x : v[column].x;
            m[1][column] = column == n ? y : v[column].y;
            m[2][column] = column == n ? 1 : v[column].w;
        }
        const double weight = determinant(m);
        sum += weight * values[n];
        all += weight;
    }
    return sum / all;
}

TEST_CASE(any_corners) {
    // Corners at places that 1/256 of a pixel can say, any w before the eye; and then the same with one corner behind it, which clipping has to cut.
    Random random;
    for (int round = 0; round < 40; ++round) {
        Canvas c(16, 16, Format::r16);
        const bool behind = round % 4 == 3;
        const float place[3][2] = {{random.between(-4, 4), random.between(-4, 4)}, {random.between(12, 20), random.between(-4, 4)}, {random.between(-4, 20), random.between(12, 24)}};
        Vertex v[3];
        const double values[3] = {random.between(0, 1), random.between(0, 1), random.between(0, 1)};
        for (int n = 0; n < 3; ++n) {
            const float w = random.between(0.5f, 8);
            v[n] = c.at(std::floor(place[n][0] * 256) / 256, std::floor(place[n][1] * 256) / 256);
            v[n].x *= w, v[n].y *= w, v[n].w = w;
            v[n].t = float(values[n]);
        }
        if (behind) {
            v[0] = v[1] = v[2] = Vertex{};
            v[0].x = -1, v[0].y = -1, v[1].x = 1, v[1].y = -1;
            v[2].x = random.between(-0.3f, 0.3f), v[2].y = random.between(2.5f, 5), v[2].w = -random.between(0.5f, 1);
            for (int n = 0; n < 3; ++n) v[n].t = float(values[n]);
        }
        for (Vertex& each : v) each.z = each.w * 0.5f;
        c.clear();
        DrawDesc d;
        d.program = shows_lane(c, Source::texcoord, 1);
        d.blend.write_mask = 0xF;
        ProgramBuilder b;
        b.output(b.value(1));
        DrawDesc marks;
        marks.program = c.program(b, "covered");
        c.draw(marks, {v[0], v[1], v[2]});
        const std::vector<uint8_t> covered = c.bytes(c.color, Format::r16);
        c.draw(d, {v[0], v[1], v[2]});
        const std::vector<uint8_t> drawn = c.bytes(c.color, Format::r16);
        int pixels = 0;
        for (uint32_t y = 0; y < 16; ++y) {
            for (uint32_t x = 0; x < 16; ++x) {
                const size_t at = (size_t(y) * 16 + x) * 2;
                if (!covered[at]) continue;
                ++pixels;
                const double expected = solved(v, values, (x + 0.5) / 8 - 1, 1 - (y + 0.5) / 8);
                CHECK_NEAR(drawn[at] | drawn[at + 1] << 8, std::min(std::max(expected, 0.0), 1.0) * 65535, 2.0);
            }
        }
        CHECK(pixels > 20);
    }
}

TEST_CASE(one_value_stays_what_it_is) {
    // The same value at every corner is that value at every pixel, whatever the perspective: tests of equality in programs count on it.
    Canvas c(16, 16);
    ProgramBuilder b;
    b.output(b.mul(b.equal(b.texcoord(), b.value(0.1f, 0.7f, 1234.567f, -3e-5f)), b.equal(b.color0(), b.value(37 / 255.0f, 1, 0, 200 / 255.0f))));
    DrawDesc d;
    d.program = c.program(b, "equal");
    std::vector<Vertex> v = c.rectangle(-3, -5, 17, 31);
    int n = 0;
    for (Vertex& each : v) {
        const float w = each.s == 0 ? 1.0f : 3.7f;
        each.x *= w, each.y *= w, each.w = w, each.z = 0.25f * w;
        each.s = 0.1f, each.t = 0.7f, each.q = 1234.567f, each.fog = -3e-5f;
        each = colored(each, 37, 255, 0, 200);
        ++n;
    }
    c.draw(d, v);
    CHECK_EQ(n, 6);
    for (uint32_t y = 0; y < 16; y += 3) for (uint32_t x = 0; x < 16; ++x) CHECK(c.pixel(x, y) == (Rgba{255, 255, 255, 255}));
}

TEST_CASE(every_input) {
    Canvas c(4, 4, Format::r16);
    std::vector<Vertex> v = c.rectangle(0, 0, 4, 4, 0.75f);
    for (Vertex& each : v) {
        each.x *= 2, each.y *= 2, each.z *= 2, each.w = 2;
        each.s = 0.125f, each.t = 0.25f, each.q = 0.375f, each.fog = 0.5f, each.s1 = 0.625f, each.t1 = 0.75f, each.u = 0.875f, each.v = 1;
        for (int lane = 0; lane < 4; ++lane) each.color0[lane] = uint8_t(10 + lane), each.color1[lane] = uint8_t(20 + lane);
    }
    for (unsigned lane = 0; lane < 4; ++lane) {
        DrawDesc d;
        auto check = [&](Source source, double expected) {
            d.program = shows_lane(c, source, lane);
            c.draw(d, v);
            CHECK_NEAR(step_at(c, 1, 2), expected * 65535, 0.51);
        };
        check(Source::texcoord, (1 + lane) / 8.0);
        check(Source::extra, (5 + lane) / 8.0);
        check(Source::color0, (10 + lane) / 255.0);
        check(Source::color1, (20 + lane) / 255.0);
    }
    // position: the centre of the pixel, the depth, 1 / w.
    ProgramBuilder b;
    b.output(ProgramBuilder::red(b.dot4(b.equal(b.position(), b.value(3.5f, 0.5f, 0.75f, 0.5f)), b.value(0.25f))));
    DrawDesc d;
    d.program = c.program(b, "position");
    c.draw(d, v);
    CHECK_EQ(step_at(c, 3, 0), 65535);
    CHECK_NEAR(step_at(c, 2, 1), 0.5 * 65535, 0.51);           // x and y are others there
}

TEST_CASE(along_a_line) {
    // s from 0 to 1 over eight pixels; with w = 1 and 3 at the ends the perspective as above.
    for (bool perspective : {false, true}) {
        Canvas c(8, 1, Format::r16);
        DrawDesc d;
        d.topology = Topology::lines;
        d.program = shows_lane(c, Source::texcoord, 0);
        Vertex a = textured(c.at(0, 0.5f), 0, 0), b = textured(c.at(8, 0.5f), 1, 0);
        if (perspective) b.x *= 3, b.y *= 3, b.w = 3;
        c.draw(d, {a, b});
        for (uint32_t x = 0; x < 8; ++x) {
            const double f = (x + 0.5) / 8, s = perspective ? f / 3 / (1 - f + f / 3) : f;
            CHECK_NEAR(step_at(c, x, 0), s * 65535, 0.6);
        }
    }
    // A point has the values of its vertex.
    Canvas c(3, 1, Format::r16);
    DrawDesc d;
    d.topology = Topology::points;
    d.program = shows_lane(c, Source::texcoord, 0);
    c.draw(d, {textured(c.at(1.2f, 0.7f), 0.25f, 0)});
    CHECK_NEAR(step_at(c, 1, 0), 0.25 * 65535, 0.51);
}

// The level of detail: a texture of 8 x 8 texels whose levels have one colour each, drawn at sizes that need one level or another.
TEST_CASE(levels) {
    Canvas c(16, 16);
    const Texture texture = c.device.create_texture({8, 8, 4, Format::r8, false});
    const uint8_t shade[4] = {40, 80, 120, 200};
    for (uint32_t level = 0; level < 4; ++level) {
        const std::vector<uint8_t> pixels(64, shade[level]);
        c.device.update_texture(texture, level, {}, pixels.data(), 8 >> level);
    }
    ProgramBuilder b;
    b.output(b.sample(0, b.texcoord()));
    DrawDesc d;
    d.program = c.program(b, "sample");
    d.textures[0] = texture;
    // `across` and `down`: texels for one pixel.
    auto red = [&](float across, float down) {
        std::vector<Vertex> v = c.rectangle(0, 0, 16, 16);
        for (Vertex& each : v) each.s *= across * 2, each.t *= down * 2;
        c.draw(d, v);
        const std::vector<int> all = c.reds();
        for (int r : all) CHECK_EQ(r, all[0]);
        return all[0];
    };
    CHECK_EQ(red(4, 4), 40);                           // no levels asked for: the largest
    d.samplers[0].mips = true;
    CHECK_EQ(red(1, 1), 40);
    CHECK_EQ(red(0.25f, 0.25f), 40);
    CHECK_EQ(red(2, 2), 80);
    CHECK_EQ(red(4, 4), 120);
    CHECK_EQ(red(8, 8), 200);
    CHECK_EQ(red(100, 100), 200);                      // smaller than the last level
    CHECK_EQ(red(1, 4), 120);                          // the longer of the two steps counts
    CHECK_EQ(red(4, 1), 120);
    CHECK_EQ(red(std::exp2(1.4f), 1), 80);             // the nearest level
    CHECK_EQ(red(std::exp2(1.6f), 1), 120);
    d.samplers[0].mip = Filter::linear;
    CHECK_EQ(red(2, 2), 80);
    CHECK_NEAR(red(std::exp2(1.25f), 1), 80 + 0.25 * 40, 0.6);
    CHECK_NEAR(red(std::exp2(2.5f), 1), 120 + 0.5 * 80, 0.6);
    CHECK_EQ(red(8, 8), 200);
}

TEST_CASE(smaller_or_larger) {
    // Two texels, black and white. Larger than the texture it is drawn with `mag`, smaller with `min`: only one of them mixes.
    Canvas c(16, 16);
    const Texture texture = c.device.create_texture({2, 2, 1, Format::r8, false});
    const uint8_t pixels[4] = {0, 255, 0, 255};
    c.device.update_texture(texture, 0, {}, pixels, 2);
    ProgramBuilder b;
    b.output(b.sample(0, b.texcoord()));
    DrawDesc d;
    d.program = c.program(b, "sample");
    d.textures[0] = texture;
    auto greys = [&](float repeats) {
        std::vector<Vertex> v = c.rectangle(0, 0, 16, 16);
        for (Vertex& each : v) each.s = each.s * repeats + 0.03f, each.t *= repeats;
        c.draw(d, v);
        int count = 0;
        for (int r : c.reds()) count += r != 0 && r != 255;
        return count;
    };
    d.samplers[0].min = Filter::linear;
    CHECK_EQ(greys(1), 0);
    CHECK(greys(11.3f) > 200);
    d.samplers[0].min = Filter::point;
    d.samplers[0].mag = Filter::linear;
    CHECK(greys(1) > 200);
    CHECK_EQ(greys(11.3f), 0);
}

TEST_CASE(blocks_change_nothing) {
    // The same picture twice: with one filter for every size, where the program runs for one pixel at a time, and with another filter for smaller pictures, where it runs for four. Nothing here is smaller than
    // its texture, so both must be the same, also at the odd borders of the target, for lines and for points.
    Canvas single(15, 13), blocks(15, 13);
    Random random;
    std::vector<uint8_t> noise(16 * 16 * 4);
    for (uint8_t& byte : noise) byte = uint8_t(random.next());
    std::vector<Vertex> v;
    for (int n = 0; n < 24; ++n) {
        const float x = random.between(-3, 18), y = random.between(-3, 16);
        v.push_back(textured(colored(single.at(x, y, 0.5f), uint8_t(random.next()), 90, 200, 255), x / 30, y / 26));
    }
    for (Topology topology : {Topology::triangles, Topology::lines, Topology::points}) {
        for (Canvas* c : {&single, &blocks}) {
            const Texture texture = c->device.create_texture({16, 16, 1, Format::rgba8, false});
            c->device.update_texture(texture, 0, {}, noise.data(), 64);
            ProgramBuilder b;
            b.output(b.mul(b.sample(0, b.texcoord()), b.color0()));
            DrawDesc d;
            d.topology = topology;
            d.program = c->program(b, "modulate");
            d.textures[0] = texture;
            d.samplers[0].mag = Filter::linear;
            d.samplers[0].min = c == &blocks ? Filter::point : Filter::linear;
            c->clear();
            c->draw(d, v);
        }
        const std::vector<int> drawn = single.reds();
        CHECK(std::any_of(drawn.begin(), drawn.end(), [](int r) { return r != 0; }));
        CHECK(single.bytes(single.color, Format::rgba8) == blocks.bytes(blocks.color, Format::rgba8));
    }
}

TEST_MAIN_BEGIN
RUN(affine_and_perspective_by_hand);
RUN(any_corners);
RUN(one_value_stays_what_it_is);
RUN(every_input);
RUN(along_a_line);
RUN(levels);
RUN(smaller_or_larger);
RUN(blocks_change_nothing);
TEST_MAIN_END
