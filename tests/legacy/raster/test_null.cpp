// The null device: the same calls give the same hash, a changed vertex another one; uploads come back; calls that no device takes are reported.
#include "nue_legacy/raster/null.hpp"
#include "nue_legacy/raster/screen.hpp"
#include "nue_test.h"

using namespace nue::legacy::raster;

static uint64_t frame(NullDevice& device, float x) {
    ProgramBuilder b;
    b.output(b.mul(b.sample(0, b.texcoord()), b.color0()));
    const Program program = device.create_program(b.finish("textured"));
    const Texture target = device.create_texture({64, 32, 1, Format::rgba8, true});
    const Texture texture = device.create_texture({2, 2, 1, Format::rgb5a1, false});
    const uint16_t pixels[4] = {0x001F, 0x03E0, 0x7C00, 0xFFFF};
    device.update_texture(texture, 0, {}, pixels, 4);
    Vertex v[3];
    v[0].x = x;
    v[1].x = 1;
    v[2].y = 1;
    PassDesc pass;
    pass.color = target;
    pass.color_load = Load::clear;
    device.begin_pass(pass);
    DrawDesc d;
    d.program = program;
    d.vertices = v;
    d.textures[0] = texture;
    device.draw(d);
    device.end_pass();
    device.present(target, {});
    return device.hash();
}

TEST_CASE(deterministic) {
    NullDevice a, b, c;
    const uint64_t first = frame(a, 0);
    CHECK(first == frame(b, 0));
    CHECK(first != frame(c, 0.5f));
    CHECK_EQ(a.counts().draws, 1u);
    CHECK_EQ(a.counts().vertices, 3u);
    CHECK_EQ(a.last_draw().vertices.size(), size_t(3));
    CHECK(a.errors().empty());
}

TEST_CASE(uploads_come_back) {
    NullDevice device;
    const Texture t = device.create_texture({4, 4, 1, Format::r8, false});
    const uint8_t pixels[2] = {7, 9};
    device.update_texture(t, 0, {1, 2, 2, 1}, pixels, 2);
    uint8_t out[16] = {};
    CHECK(device.read_back(t, {}, out, 4));
    CHECK_EQ(int(out[9]), 7);
    CHECK_EQ(int(out[10]), 9);
    CHECK_EQ(int(out[0]), 0);
}

TEST_CASE(mistakes_are_reported) {
    NullDevice device;
    device.draw({});
    CHECK(!device.errors().empty());
    ProgramBuilder b;
    b.output(b.target());
    CHECK(!device.create_program(b.finish("reads the target")));
    CHECK(!device.create_texture({0, 4, 1, Format::rgba8, false}));
}

TEST_CASE(screen_keeps_its_texture) {
    NullDevice device;
    const uint32_t pixels[4] = {1, 2, 3, 4};
    {
        Screen screen(device);
        screen.show(2, 2, Format::rgba8, pixels, 8);
        screen.show(2, 2, Format::rgba8, pixels, 8);
        CHECK_EQ(device.counts().textures, 1u);
        screen.show(4, 1, Format::rgba8, pixels, 16);
        CHECK_EQ(device.counts().textures, 2u);
        CHECK_EQ(device.counts().presents, 3u);
    }
    CHECK(device.errors().empty());
}

TEST_MAIN_BEGIN
RUN(deterministic);
RUN(uploads_come_back);
RUN(mistakes_are_reported);
RUN(screen_keeps_its_texture);
TEST_MAIN_END
