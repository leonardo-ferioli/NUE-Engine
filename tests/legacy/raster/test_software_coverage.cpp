// Which pixels a triangle, a line and a point draw: small cases counted by hand, and larger ones where every pixel must be drawn exactly once.
#include "software_support.hpp"

#include <algorithm>
#include <string>

using namespace raster_test;

// Each drawn pixel adds one to red, so what is drawn twice shows.
static DrawDesc counting() {
    DrawDesc d;
    d.blend.enable = true;
    d.blend.src = d.blend.dst = BlendFactor::one;
    return d;
}
static Vertex one(Vertex v) { return colored(v, 1, 0, 0, 0); }

// The picture as rows of digits, '.' for 0.
static std::string picture(Canvas& canvas) {
    const std::vector<int> red = canvas.reds();
    std::string text;
    for (size_t i = 0; i < red.size(); ++i) {
        text += red[i] == 0 ? '.' : red[i] < 10 ? char('0' + red[i]) : '#';
        if (i % canvas.width == canvas.width - 1) text += '\n';
    }
    return text;
}
static bool shows(Canvas& canvas, const char* expected) {
    const std::string text = picture(canvas);
    if (text == expected) return true;
    std::printf("got\n%sinstead of\n%s", text.c_str(), expected);
    return false;
}
static bool all_are(Canvas& canvas, int value) {
    const std::vector<int> red = canvas.reds();
    return std::all_of(red.begin(), red.end(), [&](int r) { return r == value; });
}

TEST_CASE(a_triangle_by_hand) {
    // (0, 0) (4, 0) (0, 4): the centres (x + 1/2, y + 1/2) with x + y + 1 < 4. On the long side, a right one, lie the centres with x + y = 3: not drawn.
    Canvas c(5, 5);
    c.draw(counting(), {one(c.at(0, 0)), one(c.at(4, 0)), one(c.at(0, 4))});
    CHECK(shows(c, "111..\n11...\n1....\n.....\n.....\n"));
    // The other half of the square: there the long side is a left one, and has them.
    c.clear();
    c.draw(counting(), {one(c.at(4, 0)), one(c.at(4, 4)), one(c.at(0, 4))});
    CHECK(shows(c, "...1.\n..11.\n.111.\n1111.\n.....\n"));
}

TEST_CASE(centres_on_the_edges) {
    // Corners in the middle of pixels: the top and left edges are drawn, the bottom and right ones not.
    Canvas c(5, 5);
    c.draw(counting(), {one(c.at(0.5f, 0.5f)), one(c.at(3.5f, 0.5f)), one(c.at(0.5f, 3.5f))});
    CHECK(shows(c, "111..\n11...\n1....\n.....\n.....\n"));
    c.clear();
    c.draw(counting(), {one(c.at(3.5f, 3.5f)), one(c.at(0.5f, 3.5f)), one(c.at(3.5f, 0.5f))});
    CHECK(shows(c, ".....\n..1..\n.11..\n.....\n.....\n"));
}

TEST_CASE(two_triangles_make_a_rectangle) {
    Canvas c(6, 4);
    std::vector<Vertex> v = c.rectangle(1, 1, 5, 3);
    for (Vertex& each : v) each = one(each);
    c.draw(counting(), v);
    CHECK(shows(c, "......\n.1111.\n.1111.\n......\n"));
    // Turned the other way round it is the same.
    c.clear();
    std::reverse(v.begin(), v.end());
    c.draw(counting(), v);
    CHECK(shows(c, "......\n.1111.\n.1111.\n......\n"));
}

// A square cut into triangles around a place inside it, with corners anywhere on its sides: whatever the edges do, every pixel is drawn once.
TEST_CASE(shared_edges) {
    Random random;
    for (int round = 0; round < 60; ++round) {
        const uint32_t size = 24;
        Canvas c(size, size);
        const float limit = float(size);
        float x = random.between(1, limit - 1), y = random.between(1, limit - 1);
        if (round % 3 == 0) x = std::floor(x), y = std::floor(y);                             // corners of pixels
        if (round % 3 == 1) x = std::floor(x) + 0.5f, y = std::floor(y) + 0.5f;               // and their centres
        std::vector<Vertex> around;
        for (int side = 0; side < 4; ++side) {
            std::vector<float> places = {0};
            for (int n = 0; n < round % 7; ++n) places.push_back(round % 2 ? random.between(0, limit) : std::floor(random.between(0, limit)) + 0.5f);
            std::sort(places.begin(), places.end());
            for (float p : places) around.push_back(one(side == 0 ? c.at(p, 0) : side == 1 ? c.at(limit, p) : side == 2 ? c.at(limit - p, limit) : c.at(0, limit - p)));
        }
        std::vector<Vertex> v;
        for (size_t n = 0; n < around.size(); ++n) {
            v.push_back(one(c.at(x, y)));
            v.push_back(around[n]);
            v.push_back(around[(n + 1) % around.size()]);
        }
        c.draw(counting(), v);
        const bool once = all_are(c, 1);
        CHECK(once);
        if (!once) std::printf("round %d, around %g, %g\n%s", round, double(x), double(y), picture(c).c_str());
    }
}

TEST_CASE(indices) {
    Canvas c(4, 4);
    const std::vector<Vertex> v = {one(c.at(0, 0)), one(c.at(4, 0)), one(c.at(0, 4)), one(c.at(4, 4))};
    const std::vector<uint32_t> indices = {0, 1, 2, 1, 3, 2, 0, 1};                          // two of them are too few for a triangle
    DrawDesc d = counting();
    d.indices = indices;
    c.draw(d, v);
    CHECK(all_are(c, 1));
}

TEST_CASE(culling) {
    Canvas c(4, 4);
    const std::vector<Vertex> clockwise = {one(c.at(0, 0)), one(c.at(4, 0)), one(c.at(0, 4))}, other = {clockwise[0], clockwise[2], clockwise[1]};          // as seen on the screen, y downwards
    for (Cull cull : {Cull::none, Cull::clockwise, Cull::counter_clockwise}) {
        DrawDesc d = counting();
        d.cull = cull;
        c.clear();
        c.draw(d, clockwise);
        CHECK_EQ(c.reds()[0], cull == Cull::clockwise ? 0 : 1);
        c.clear();
        c.draw(d, other);
        CHECK_EQ(c.reds()[0], cull == Cull::counter_clockwise ? 0 : 1);
    }
}

TEST_CASE(viewport_and_scissor) {
    Canvas c(6, 5);
    // The whole of clip space lands in the viewport.
    std::vector<Vertex> v = {one(at_pixel(0, 0, 1, 1)), one(at_pixel(1, 0, 1, 1)), one(at_pixel(0, 1, 1, 1)), one(at_pixel(1, 0, 1, 1)), one(at_pixel(1, 1, 1, 1)), one(at_pixel(0, 1, 1, 1))};
    DrawDesc d = counting();
    d.viewport = {1, 1, 3, 2};
    c.draw(d, v);
    CHECK(shows(c, "......\n.111..\n.111..\n......\n......\n"));
    // What goes beyond it is not drawn, and the scissor takes more away.
    for (Vertex& each : v) {
        each.x *= 3;
        each.y *= 3;
    }
    c.clear();
    c.draw(d, v);
    CHECK(shows(c, "......\n.111..\n.111..\n......\n......\n"));
    d.scissor = {2, 0, 9, 2};
    c.clear();
    c.draw(d, v);
    CHECK(shows(c, "......\n..11..\n......\n......\n......\n"));
    d.viewport = {-2, -1, 5, 4};                      // partly outside of the target
    d.scissor = {};
    c.clear();
    c.draw(d, v);
    CHECK(shows(c, "111...\n111...\n111...\n......\n......\n"));
    d.scissor = {10, 10, 3, 3};                       // a scissor where nothing is
    c.draw(d, v);
    CHECK(shows(c, "111...\n111...\n111...\n......\n......\n"));
}

TEST_CASE(depth_limits) {
    // z goes from -1/2 at the top to 1/2 at the bottom: seen from the middle on.
    Canvas c(8, 8);
    c.draw(counting(), {one(c.at(0, 0, -0.5f)), one(c.at(8, 0, -0.5f)), one(c.at(0, 8, 0.5f))});
    CHECK(shows(c, "........\n........\n........\n........\n111.....\n11......\n1.......\n........\n"));
    // And from 1/2 to 3/2: seen down to the middle.
    c.clear();
    c.draw(counting(), {one(c.at(0, 0, 0.5f)), one(c.at(8, 0, 0.5f)), one(c.at(0, 8, 1.5f))});
    CHECK(shows(c, "1111111.\n111111..\n11111...\n1111....\n........\n........\n........\n........\n"));
    // Both limits themselves are seen.
    for (float z : {0.0f, 1.0f}) {
        c.clear();
        std::vector<Vertex> v = c.rectangle(0, 0, 8, 8, z);
        for (Vertex& each : v) each = one(each);
        c.draw(counting(), v);
        CHECK(all_are(c, 1));
    }
}

TEST_CASE(behind_the_eye) {
    // Two corners before the eye, at the lower corners of the picture, and one behind it, at (0, 3) of clip space with w = -1. The sides leave the picture at the lower corners and go outwards and up without
    // end, so the triangle covers all of it. z = w / 2 everywhere.
    Canvas c(8, 8);
    Vertex a, b, behind;
    a.x = -1, a.y = -1, a.z = 0.5f, a.w = 1;
    b.x = 1, b.y = -1, b.z = 0.5f, b.w = 1;
    behind.x = 0, behind.y = 3, behind.z = -0.5f, behind.w = -1;
    c.draw(counting(), {one(a), one(b), one(behind)});
    CHECK(all_are(c, 1));
    // All behind: nothing.
    c.clear();
    for (Vertex* v : {&a, &b}) v->z = -0.5f, v->w = -1;
    c.draw(counting(), {one(a), one(b), one(behind)});
    CHECK(all_are(c, 0));
}

TEST_CASE(large_triangles) {
    // Corners far beyond the picture, up to where only clipping keeps the numbers small.
    for (float size : {16.0f, 4096.0f, 1e6f, 1e9f, 1e12f}) {
        Canvas c(7, 7);
        Vertex a, b, e, f;
        a.x = -size, a.y = -size;
        b.x = size, b.y = -size;
        e.x = -size, e.y = size;
        f.x = size, f.y = size;
        c.draw(counting(), {one(a), one(b), one(e), one(b), one(f), one(e)});
        CHECK(all_are(c, 1));
    }
}

TEST_CASE(what_is_no_place) {
    Canvas c(4, 4);
    for (float bad : {float(NAN), float(INFINITY), -float(INFINITY)}) {
        std::vector<Vertex> v = {one(c.at(0, 0)), one(c.at(4, 0)), one(c.at(0, 4))};
        v[1].x = bad;
        c.draw(counting(), v);
        v[1] = v[0];
        v[1].w = bad;
        c.draw(counting(), v);
    }
    c.draw(counting(), {one(c.at(0, 0)), one(c.at(2, 2)), one(c.at(4, 4))});           // no area
    CHECK(all_are(c, 0));
    // Numbers that are places, but where nothing is exact any more: whatever is drawn, the program goes on.
    std::vector<Vertex> v = {one(c.at(0, 0)), one(c.at(4, 0)), one(c.at(0, 4))};
    v[1].x = 3e38f;
    v[2].y = -3e38f;
    v[2].w = 1e-38f;
    c.draw(counting(), v);
    DrawDesc d = counting();
    d.topology = Topology::lines;
    c.draw(d, v);
    d.topology = Topology::points;
    c.draw(d, v);
}

TEST_CASE(points) {
    Canvas c(5, 3);
    DrawDesc d = counting();
    d.topology = Topology::points;
    // The pixel that holds the place; on a border the one to the right and below.
    c.draw(d, {one(c.at(0.5f, 0.5f)), one(c.at(2, 1)), one(c.at(4.99f, 2.99f)), one(c.at(5, 2)), one(c.at(-0.01f, 1))});
    CHECK(shows(c, "1....\n..1..\n....1\n"));
}

TEST_CASE(lines) {
    Canvas c(8, 5);
    DrawDesc d = counting();
    d.topology = Topology::lines;
    // From centre to centre: the last pixel is the beginning of the next line, and not drawn.
    c.draw(d, {one(c.at(1.5f, 1.5f)), one(c.at(5.5f, 1.5f))});
    CHECK(shows(c, "........\n.1111...\n........\n........\n........\n"));
    c.clear();
    c.draw(d, {one(c.at(5.5f, 1.5f)), one(c.at(1.5f, 1.5f))});
    CHECK(shows(c, "........\n..1111..\n........\n........\n........\n"));
    c.clear();
    c.draw(d, {one(c.at(2.5f, 0.5f)), one(c.at(2.5f, 4.5f))});
    CHECK(shows(c, "..1.....\n..1.....\n..1.....\n..1.....\n........\n"));
    c.clear();
    c.draw(d, {one(c.at(0.5f, 0.5f)), one(c.at(4.5f, 4.5f))});
    CHECK(shows(c, "1.......\n.1......\n..1.....\n...1....\n........\n"));
    // Six to the right and three down: in the middle of each column the line is in the row 0, 1, 1, 2, 2, 3 (0, 1/2, 1, 3/2, 2, 5/2 below the first centre; a half belongs to the row below).
    c.clear();
    c.draw(d, {one(c.at(0.5f, 0.5f)), one(c.at(6.5f, 3.5f))});
    CHECK(shows(c, "1.......\n.11.....\n...11...\n.....1..\n........\n"));
    // One that goes nowhere; and one that ends beside the centre of the fourth pixel, but still in its diamond: that pixel is not drawn. When it ends near the corner of the pixel, outside of the diamond, it is.
    c.clear();
    c.draw(d, {one(c.at(2.5f, 2.5f)), one(c.at(2.5f, 2.5f)), one(c.at(0.5f, 0.5f)), one(c.at(3.95f, 0.5f))});
    CHECK(shows(c, "111.....\n........\n........\n........\n........\n"));
    c.clear();
    c.draw(d, {one(c.at(0.5f, 0.5f)), one(c.at(3.95f, 0.95f))});
    CHECK(shows(c, "1111....\n........\n........\n........\n........\n"));
    // The same where it begins: past the centre, in the diamond, it is drawn; near the corner it is not.
    c.clear();
    c.draw(d, {one(c.at(0.9f, 0.5f)), one(c.at(3.5f, 0.5f)), one(c.at(0.95f, 2.95f)), one(c.at(3.5f, 2.95f))});
    CHECK(shows(c, "111.....\n........\n.11.....\n........\n........\n"));
}

TEST_CASE(a_chain_of_lines) {
    // A closed chain draws every one of its pixels once, corners too: around a rectangle, and around polygons whose lines do not come near each other.
    Canvas c(12, 9);
    DrawDesc d = counting();
    d.topology = Topology::lines;
    auto chain = [&](const std::vector<Vertex>& corners) {
        std::vector<Vertex> v;
        for (size_t n = 0; n < corners.size(); ++n) {
            v.push_back(one(corners[n]));
            v.push_back(one(corners[(n + 1) % corners.size()]));
        }
        c.clear();
        c.draw(d, v);
    };
    chain({c.at(1.5f, 1.5f), c.at(9.5f, 1.5f), c.at(9.5f, 7.5f), c.at(1.5f, 7.5f)});
    CHECK(shows(c, "............\n.111111111..\n.1.......1..\n.1.......1..\n.1.......1..\n.1.......1..\n.1.......1..\n.111111111..\n............\n"));
    chain({c.at(5.5f, 0.5f), c.at(9.5f, 4.5f), c.at(5.5f, 8.5f), c.at(1.5f, 4.5f)});
    CHECK(shows(c, ".....1......\n....1.1.....\n...1...1....\n..1.....1...\n.1.......1..\n..1.....1...\n...1...1....\n....1.1.....\n.....1......\n"));
}

TEST_CASE(lines_beyond_the_picture) {
    Canvas c(6, 3);
    DrawDesc d = counting();
    d.topology = Topology::lines;
    c.draw(d, {one(c.at(-1000, 1.5f)), one(c.at(1000, 1.5f))});
    CHECK(shows(c, "......\n111111\n......\n"));
    // Half of it is nearer than the picture begins.
    c.clear();
    c.draw(d, {one(c.at(0, 1.5f, -0.5f)), one(c.at(6, 1.5f, 0.5f))});
    CHECK(shows(c, "......\n...111\n......\n"));
    // One end behind the eye: from the middle of the picture to the left without end.
    c.clear();
    Vertex a, b;
    a.x = 0, a.y = 0, a.z = 0.5f, a.w = 1;
    b.x = -2, b.y = 0, b.z = -0.5f, b.w = -1;
    c.draw(d, {one(a), one(b)});
    CHECK(shows(c, "......\n111...\n......\n"));
}

TEST_MAIN_BEGIN
RUN(a_triangle_by_hand);
RUN(centres_on_the_edges);
RUN(two_triangles_make_a_rectangle);
RUN(shared_edges);
RUN(indices);
RUN(culling);
RUN(viewport_and_scissor);
RUN(depth_limits);
RUN(behind_the_eye);
RUN(large_triangles);
RUN(what_is_no_place);
RUN(points);
RUN(lines);
RUN(a_chain_of_lines);
RUN(lines_beyond_the_picture);
TEST_MAIN_END
