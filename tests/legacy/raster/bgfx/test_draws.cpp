// Draws on the graphics cards of this machine, with states that change from one small tile to the next: every blend factor and operation, write masks, every comparison and stencil operation, the bias of the
// depth; culling, viewports and scissors; samplers; points; and what a draw leaves out. The expected pictures are the CPU device's. The numbers are chosen so that no pixel depends on the last bit of one.
#include "raster/software_scenes.hpp"
#include "renderers.hpp"

#include <limits>

using namespace raster_test;

namespace {

int renderers = 0;
constexpr int kTile = 8, kTiles = int(kSceneSize) / kTile;

std::string in(const char* renderer, const char* what, uint32_t n) { return std::string(renderer) + ", " + what + " " + std::to_string(n); }

PixelProgram constant_color() {
    ProgramBuilder b;
    b.output(b.constant(0));
    return b.finish("constant");
}

struct Pictures {                                              // a target of any format with a depth buffer
    Device& device;
    Format format;
    Texture color, depth;
    Program plain, constant;
    Pictures(Device& d, Format f) : device(d), format(f) {
        color = device.create_texture({kSceneSize, kSceneSize, 1, f, true});
        depth = device.create_texture({kSceneSize, kSceneSize, 1, Format::depth, true});
        plain = device.create_program(scenes::plain());
        constant = device.create_program(constant_color());
    }
    ~Pictures() {
        device.destroy(color);
        device.destroy(depth);
        device.destroy(plain);
        device.destroy(constant);
    }
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;
    void begin() {
        PassDesc pass;
        pass.color = color;
        pass.depth = depth;
        pass.color_load = pass.depth_load = pass.stencil_load = Load::clear;
        device.begin_pass(pass);
    }
    void draw(DrawDesc d, const std::vector<Vertex>& vertices) {
        d.vertices = vertices;
        device.draw(d);
    }
    std::vector<uint8_t> end() {
        device.end_pass();
        std::vector<uint8_t> all = pixels_of(device, color, format, kSceneSize, kSceneSize);
        return all;
    }
    std::vector<uint8_t> words() { return pixels_of(device, depth, Format::depth, kSceneSize, kSceneSize); }
};

std::vector<Vertex> tile(int n, float z, const uint8_t (*colors)[4] = nullptr) {
    const float left = float(n % kTiles * kTile), top = float(n / kTiles * kTile);
    Vertex v[4];
    for (int i = 0; i < 4; ++i) {
        v[i] = scenes::vertex(left + float(i % 2 * kTile), top + float(i / 2 * kTile), z);
        if (colors) for (int channel = 0; channel < 4; ++channel) v[i].color0[channel] = colors[i][channel];
    }
    return {v[0], v[1], v[2], v[1], v[3], v[2]};
}

// Whether a pixel's centre lies so near to an edge that rounding decides.
bool on_an_edge(const float (&p)[3][2]) {
    for (int e = 0; e < 3; ++e) {
        const double ax = p[e][0], ay = p[e][1], dx = p[(e + 1) % 3][0] - ax, dy = p[(e + 1) % 3][1] - ay, length = std::sqrt(dx * dx + dy * dy);
        if (length < 1) return true;
        for (int y = 0; y < int(kSceneSize); ++y) for (int x = 0; x < int(kSceneSize); ++x) if (std::fabs((x + 0.5 - ax) * dy - (y + 0.5 - ay) * dx) / length < 1.0 / 64) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(blending) {
    renderers = on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        for (const Format f : {Format::rgba8, Format::rgba16f}) {
            for (uint32_t n = 0; n < 6; ++n) {
                auto picture = [&](Device& device) {
                    Pictures p(device, f);
                    Random random;
                    random.state += n + 1;
                    p.begin();
                    for (int t = 0; t < kTiles * kTiles; ++t) {
                        Float4 below[1];
                        for (float* c : {&below[0].x, &below[0].y, &below[0].z, &below[0].w}) *c = f == Format::rgba8 ? float(random.below(256)) / 255.0f : float(random.below(33)) / 16.0f;        // which the format holds exactly
                        DrawDesc d;
                        d.program = p.constant;
                        d.constants = below;
                        p.draw(d, tile(t, 0.5f));
                        d = {};
                        d.program = p.plain;
                        d.blend.enable = random.below(8) != 0;
                        // In the first two pictures every factor has its turn on both sides.
                        d.blend.src = BlendFactor(n < 2 ? uint32_t(t) % 12 : random.below(12));
                        d.blend.dst = BlendFactor(n < 2 ? (uint32_t(t) / 5 + n * 6) % 12 : random.below(12));
                        d.blend.src_alpha = BlendFactor(random.below(12));
                        d.blend.dst_alpha = BlendFactor(random.below(12));
                        d.blend.op = n < 2 ? BlendOp::add : BlendOp(random.below(5));
                        d.blend.op_alpha = n < 2 ? BlendOp::add : BlendOp(random.below(5));
                        d.blend.write_mask = uint8_t(random.below(4) ? 15 : random.below(16));
                        d.blend.constant = {float(random.below(256)) / 255.0f, float(random.below(256)) / 255.0f, float(random.below(256)) / 255.0f, float(random.below(256)) / 255.0f};
                        uint8_t colors[4][4];
                        for (auto& corner : colors) for (uint8_t& c : corner) c = uint8_t(random.below(256));
                        p.draw(d, tile(t, 0.5f, colors));
                    }
                    return p.end();
                };
                // A graphics card may blend with the 8 bits of the target, and then the colour, the factors and both products are rounded, each by half a step (Mesa's CPU renderer does). Mostly that is one
                // step in the end, and in a pixel here and there two.
                const std::vector<uint8_t> mine = picture(graphics), expected = picture(software);
                const std::string what = in(name, f == Format::rgba8 ? "blending" : "blending in halves", n);
                CHECK(alike(what.c_str(), f, kSceneSize, mine, expected, 2));
                if (f == Format::rgba8) CHECK(alike(what.c_str(), f, kSceneSize, mine, expected, 1, kSceneSize * kSceneSize / 200));
            }
        }
    });
}

TEST_CASE(depth_and_stencil) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        for (uint32_t n = 0; n < 8; ++n) {
            auto picture = [&](Device& device, std::vector<uint8_t>& words) {
                Pictures p(device, Format::rgba8);
                Random random;
                random.state += n + 100;
                p.begin();
                for (int t = 0; t < kTiles * kTiles; ++t) {
                    const float below = float(random.below(9)) / 8, above = float(random.below(9)) / 8;
                    DrawDesc d;
                    d.program = p.plain;
                    d.depth.write = d.depth.stencil = true;
                    d.depth.stencil_pass = StencilOp::replace;
                    d.depth.stencil_reference = uint8_t(random.below(4) ? random.below(4) : 255 - random.below(3));
                    const uint8_t dark[4][4] = {{60, 0, 90, 255}, {60, 0, 90, 255}, {60, 0, 90, 255}, {60, 0, 90, 255}}, light[4][4] = {{200, 255, 0, 255}, {200, 255, 0, 255}, {200, 255, 0, 255}, {200, 255, 0, 255}};
                    p.draw(d, tile(t, below, dark));
                    d.depth = {};
                    d.depth.test = random.below(4) != 0;
                    d.depth.write = random.below(2) != 0;
                    d.depth.compare = Compare(uint32_t(t) % 8);
                    d.depth.bias = random.below(2) ? 0 : float(int(random.below(9)) - 4) / 8;
                    d.depth.stencil = random.below(4) != 0;
                    d.depth.stencil_compare = Compare(random.below(8));
                    d.depth.stencil_fail = StencilOp(random.below(6));
                    d.depth.stencil_depth_fail = StencilOp(random.below(6));
                    d.depth.stencil_pass = StencilOp(uint32_t(t) / 8 % 6);
                    d.depth.stencil_reference = uint8_t(random.below(4) ? random.below(4) : 255 - random.below(3));
                    d.depth.stencil_read_mask = uint8_t(random.below(2) ? 255 : random.below(256));
                    d.depth.stencil_write_mask = uint8_t(random.below(2) ? 255 : random.below(256));
                    p.draw(d, tile(t, above, light));
                }
                std::vector<uint8_t> all = p.end();
                words = p.words();
                return all;
            };
            std::vector<uint8_t> mine, expected;
            CHECK(alike(in(name, "depth and stencil", n).c_str(), Format::rgba8, kSceneSize, picture(graphics, mine), picture(software, expected), 0));
            CHECK(alike(in(name, "the words of depth and stencil", n).c_str(), Format::depth, kSceneSize, mine, expected, 1));
        }
    });
}

// Triangles that turn either way, on viewports and scissors that reach beyond the target.
TEST_CASE(shapes_and_places) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        for (uint32_t n = 0; n < 6; ++n) {
            auto picture = [&](Device& device) {
                Pictures p(device, Format::rgba8);
                Random random;
                random.state += n + 200;
                p.begin();
                for (int drawn = 0; drawn < 40;) {
                    DrawDesc d;
                    d.program = p.plain;
                    d.cull = Cull(random.below(3));
                    if (random.below(2)) d.viewport = {int32_t(random.below(60)) - 20, int32_t(random.below(60)) - 20, 16 + int32_t(random.below(80)), 16 + int32_t(random.below(80))};
                    if (random.below(2)) d.scissor = {int32_t(random.below(50)) - 10, int32_t(random.below(50)) - 10, 8 + int32_t(random.below(60)), 8 + int32_t(random.below(60))};
                    const Rect view = d.viewport.width ? d.viewport : Rect{0, 0, int32_t(kSceneSize), int32_t(kSceneSize)};
                    float place[3][2];                         // on sixteenths of a pixel, inside the viewport
                    for (auto& corner : place) corner[0] = float(view.x) + float(random.below(uint32_t(view.width) * 16)) / 16, corner[1] = float(view.y) + float(random.below(uint32_t(view.height) * 16)) / 16;
                    std::vector<Vertex> vertices;
                    for (const auto& corner : place) {
                        Vertex v;
                        v.w = float(1 + random.below(4));      // the colours bend with it, the edges do not
                        v.x = ((corner[0] - float(view.x)) * 2 / float(view.width) - 1) * v.w;
                        v.y = (1 - (corner[1] - float(view.y)) * 2 / float(view.height)) * v.w;
                        v.z = 0.5f * v.w;
                        vertices.push_back(scenes::color(v, uint8_t(random.below(256)), uint8_t(random.below(256)), uint8_t(random.below(256))));
                    }
                    if (on_an_edge(place)) continue;
                    p.draw(d, vertices);
                    ++drawn;
                }
                return p.end();
            };
            CHECK(alike(in(name, "triangles", n).c_str(), Format::rgba8, kSceneSize, picture(graphics), picture(software), 1));
        }
        // Through the plane in front of the eye and through the far one. Where exactly the cut goes is a matter of the last bits, for the pixels on it.
        auto picture = [&](Device& device) {
            Pictures p(device, Format::rgba8);
            p.begin();
            DrawDesc d;
            d.program = p.plain;
            auto corner = [](float x, float y, float z, float w, uint8_t r, uint8_t g) { Vertex v; v.x = x, v.y = y, v.z = z, v.w = w; return scenes::color(v, r, g, 40); };
            p.draw(d, {corner(-1.1f, -0.9f, 0.3f, 1.3f, 255, 0), corner(1.3f, -1.1f, 0.4f, 1.2f, 0, 255), corner(0.2f, 1.7f, -0.9f, -0.7f, 90, 90)});
            p.draw(d, {corner(-0.9f, 0.2f, 0.3f, 1, 10, 250), corner(0.93f, 0.31f, 1.8f, 1.1f, 250, 10), corner(0.12f, 0.95f, 0.5f, 1, 200, 200)});
            return p.end();
        };
        CHECK(alike(in(name, "clipped triangles", 0).c_str(), Format::rgba8, kSceneSize, picture(graphics), picture(software), 1, 12));
    });
}

TEST_CASE(points_and_what_is_left_out) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        auto points = [&](Device& device) {
            Pictures p(device, Format::rgba8);
            Random random;
            p.begin();
            DrawDesc d;
            d.program = p.plain;
            d.topology = Topology::points;
            d.viewport = {5, 3, 50, 57};
            std::vector<Vertex> all;
            for (int n = 0; n < 300; ++n) {
                Vertex v;                                      // anywhere in its pixel but on the edge
                v.w = float(1 + random.below(3));
                v.x = ((float(random.below(50)) + 0.1f + float(random.below(9)) / 10) * 2 / 50 - 1) * v.w;
                v.y = (1 - (float(random.below(57)) + 0.1f + float(random.below(9)) / 10) * 2 / 57) * v.w;
                all.push_back(scenes::color(v, uint8_t(random.below(256)), uint8_t(random.below(256)), uint8_t(random.below(256))));
            }
            p.draw(d, all);
            return p.end();
        };
        CHECK(alike(in(name, "points", 0).c_str(), Format::rgba8, kSceneSize, points(graphics), points(software), 0));

        auto broken = [&](Device& device) {
            Pictures p(device, Format::rgba8);
            p.begin();
            DrawDesc d;
            d.program = p.plain;
            std::vector<Vertex> all;
            for (int n = 0; n < 6; ++n) for (const Vertex& v : tile(9 * n, 0.5f)) all.push_back(scenes::color(v, uint8_t(40 * n), 200, 90));
            all[7].x = std::numeric_limits<float>::infinity();
            all[13].w = std::numeric_limits<float>::quiet_NaN();
            p.draw(d, all);                                    // two triangles of the second and third tile are missing
            std::vector<uint32_t> indices;
            for (uint32_t n = 0; n < 36; ++n) indices.push_back(35 - n);
            indices[4] = 36;
            for (Vertex& v : all) v.y -= 0.25f, v.color0[2] = 255;
            d.indices = indices;
            p.draw(d, all);                                    // and one because of its index
            d = {};
            d.program = p.constant;                            // without its constant: black
            p.draw(d, tile(63, 0.5f));
            return p.end();
        };
        CHECK(alike(in(name, "what is left out", 0).c_str(), Format::rgba8, kSceneSize, broken(graphics), broken(software), 1));
    });
}

TEST_CASE(samplers) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        ProgramBuilder b;
        b.output(b.sample(3, b.texcoord()));
        const PixelProgram sampling = b.finish("sampling");
        for (const Format f : {Format::rgba8, Format::rgb5a1, Format::r8, Format::r16}) {
            auto picture = [&](Device& device) {
                Pictures p(device, Format::rgba8);
                std::vector<uint8_t> texels(16 * 8 * bytes_per_pixel(f));
                Random random;
                for (uint8_t& t : texels) t = uint8_t(random.next());
                const Texture texture = device.create_texture({16, 8, 1, f, false});
                device.update_texture(texture, 0, {}, texels.data(), 16 * bytes_per_pixel(f));
                const Program program = device.create_program(sampling);
                p.begin();
                for (uint32_t n = 0; n < 18; ++n) {            // nine ways to go on beyond the edge, each with both filters
                    DrawDesc d;
                    d.program = program;
                    d.textures[3] = texture;
                    d.samplers[3].u = Wrap(n % 3);
                    d.samplers[3].v = Wrap(n / 3 % 3);
                    d.samplers[3].min = d.samplers[3].mag = n < 9 ? Filter::point : Filter::linear;
                    d.viewport = {int32_t(n % 6 * 10), int32_t(n / 6 * 20), 10, 20};
                    const float s0 = -1.6953125f, s1 = 2.2890625f, t0 = -1.3125f, t1 = 1.8125f;       // no pixel nearer than a sixteenth to the edge of a texel
                    const Vertex v[4] = {scenes::texel(scenes::vertex(0, 0), s0, t0), scenes::texel(scenes::vertex(64, 0), s1, t0), scenes::texel(scenes::vertex(0, 64), s0, t1), scenes::texel(scenes::vertex(64, 64), s1, t1)};
                    p.draw(d, {v[0], v[1], v[2], v[1], v[3], v[2]});
                }
                std::vector<uint8_t> all = p.end();
                device.destroy(texture);
                device.destroy(program);
                return all;
            };
            CHECK(alike(in(name, "samplers, format", uint32_t(f)).c_str(), Format::rgba8, kSceneSize, picture(graphics), picture(software), 2));
        }
    });
}

TEST_MAIN_BEGIN
RUN(blending);
if (renderers == 0) {
    std::printf("no renderer of bgfx starts here: skipped\n");
    status_ = 77;
} else {
    RUN(depth_and_stencil);
    RUN(shapes_and_places);
    RUN(points_and_what_is_left_out);
    RUN(samplers);
}
TEST_MAIN_END
