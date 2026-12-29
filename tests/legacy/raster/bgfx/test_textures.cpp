// Textures on the graphics cards of this machine: every format in and out, drawn to and cleared; copies of every kind; depth and stencil as words; and textures that change while a frame is being drawn. The
// expected bytes are what went in, or the CPU device's.
#include "renderers.hpp"

using namespace raster_test;

namespace {

int renderers = 0;
constexpr uint32_t kWidth = 40, kHeight = 24;                  // no power of two, and rows whose length no graphics card likes
constexpr Format kColors[] = {Format::rgba8, Format::rgb5a1, Format::r8, Format::r16, Format::rgba16f};
constexpr const char* kNames[] = {"rgba8", "rgb5a1", "r8", "r16", "rgba16f", "depth"};

struct Name {                                                  // "vulkan, rgba8, what is done"
    std::string text;
    Name(const char* renderer, Format f, const std::string& what) : text(std::string(renderer) + ", " + kNames[unsigned(f)] + ", " + what) {}
    operator const char*() const { return text.c_str(); }
};

std::vector<uint8_t> noise(Format f, uint32_t pixels, uint32_t seed) {
    Random random;
    random.state += seed;
    std::vector<uint8_t> all(size_t(pixels) * bytes_per_pixel(f));
    for (uint8_t& b : all) b = uint8_t(random.next());
    if (f == Format::rgba16f) for (size_t n = 1; n < all.size(); n += 2) all[n] = uint8_t((all[n] & 0x83) | (8 + all[n] / 4 % 10) << 2);       // from 1/128 to 8: numbers that no host rounds
    return all;
}
Texture made(Device& device, Format f, bool target, uint32_t seed, uint32_t width = kWidth, uint32_t height = kHeight) {
    const Texture t = device.create_texture({width, height, 1, f, target});
    device.update_texture(t, 0, {}, noise(f, width * height, seed).data(), width * bytes_per_pixel(f));
    return t;
}
std::vector<uint8_t> all_of(Device& device, Texture t, Format f) { return pixels_of(device, t, f, kWidth, kHeight); }

Vertex at(float x, float y, float s = 0, float t = 0) {        // in pixels of kWidth x kHeight
    Vertex v;
    v.x = x * 2 / kWidth - 1, v.y = 1 - y * 2 / kHeight, v.z = 0.5f;
    v.s = s, v.t = t;
    return v;
}
std::vector<Vertex> rectangle(float left, float top, float right, float bottom) {
    const Vertex a = at(left, top), b = at(right, top, 1), c = at(left, bottom, 0, 1), d = at(right, bottom, 1, 1);
    return {a, b, c, b, d, c};
}

}  // namespace

// The bytes of a layer come back as they went in, all of them and a part, also after a part was replaced.
TEST_CASE(in_and_out) {
    renderers = on_every_renderer({}, [](Device& graphics, Device&, const char* name) {
        for (Format f : kColors) {
            for (const bool target : {false, true}) {
                const uint32_t each = bytes_per_pixel(f);
                std::vector<uint8_t> all = noise(f, kWidth * kHeight, 1);
                const Texture t = made(graphics, f, target, 1);
                CHECK(alike(Name(name, f, "in and out"), f, kWidth, all_of(graphics, t, f), all, 0));
                const std::vector<uint8_t> part = noise(f, 7 * 5, 2);
                graphics.update_texture(t, 0, {30, 11, 7, 5}, part.data(), 7 * each);
                for (uint32_t y = 0; y < 5; ++y) std::memcpy(&all[((11 + y) * kWidth + 30) * each], &part[size_t(y) * 7 * each], 7 * each);
                CHECK(alike(Name(name, f, "a part replaced"), f, kWidth, all_of(graphics, t, f), all, 0));
                CHECK(alike(Name(name, f, "a part read"), f, 7, pixels_of(graphics, t, f, 0, 0, {30, 11, 7, 5}), part, 0));
                graphics.destroy(t);
            }
        }
    });
}

// Drawn to, cleared, and read by a program: with numbers of the format, not of 8 bits.
TEST_CASE(drawn_to) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        ProgramBuilder b;                                      // exact numbers, from the place of the pixel
        b.output(b.mad(b.position(), b.value(1.0f / 64, 1.0f / 32, 0.5f, 0.25f), b.value(0.01f, 0.02f, 0.3f, 0.3f)));
        const PixelProgram slope = b.finish("slope");
        ProgramBuilder r;
        r.output(r.mul(r.fetch(0, r.mul(r.floor(r.position()), r.value(1, 1, 0, 0))), r.constant(0)));
        const PixelProgram reading = r.finish("reading");
        for (Format f : kColors) {
            auto picture = [&](Device& device, int which) {
                const Texture t = made(device, f, true, 3), source = made(device, f, false, 4);
                PassDesc pass;
                pass.color = t;
                pass.color_load = which ? Load::clear : Load::keep;
                pass.clear_color = which == 1 ? Float4{0.1234f, 0.7f, 1.0f / 3, 1} : Float4{1, 0, 1, 0};
                const Program program = device.create_program(which == 2 ? reading : slope);
                const Float4 one[] = {{1, 1, 1, 1}};
                const std::vector<Vertex> vertices = rectangle(3, 4, 33, 20);
                DrawDesc d;
                d.program = program;
                d.vertices = vertices;
                d.constants = one;
                d.textures[0] = source;
                device.begin_pass(pass);
                if (which != 1) device.draw(d);
                device.end_pass();
                std::vector<uint8_t> all = all_of(device, t, f);
                device.destroy(program);
                device.destroy(t);
                device.destroy(source);
                return all;
            };
            const char* what[] = {"drawn over", "cleared", "read by a program"};
            for (int which = 0; which < 3; ++which) CHECK(alike(Name(name, f, what[which]), f, kWidth, picture(graphics, which), picture(software, which), 1));
        }
        // More than 1, which only this format holds.
        const Texture t = graphics.create_texture({kWidth, kHeight, 1, Format::rgba16f, true}), other = software.create_texture({kWidth, kHeight, 1, Format::rgba16f, true});
        PassDesc pass;
        pass.color_load = Load::clear;
        pass.clear_color = {2.5f, -1, 1000, 0.001f};
        pass.color = t;
        graphics.begin_pass(pass);
        graphics.end_pass();
        pass.color = other;
        software.begin_pass(pass);
        software.end_pass();
        CHECK(alike(Name(name, Format::rgba16f, "cleared with more than 1"), Format::rgba16f, kWidth, all_of(graphics, t, Format::rgba16f), all_of(software, other, Format::rgba16f), 1));
    });
}

TEST_CASE(copies) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        // The sizes are such that no smooth copy is exactly half way between two texels: rgb5a1 has one bit of alpha, and half of it is 0 on one graphics card and 1 on another.
        const struct { const char* what; Rect to, from; } cases[] = {
            {"all of it", {}, {}},
            {"a part", {3, 2, 17, 9}, {20, 13, 17, 9}},
            {"larger", {1, 1, 37, 20}, {5, 7, 11, 6}},
            {"smaller", {30, 3, 7, 5}, {2, 1, 33, 21}},
            {"one texel", {0, 0, 40, 24}, {39, 23, 1, 1}},
        };
        for (Format to : kColors) {
            for (Format from : {to, Format::rgba8, Format::rgba16f}) {
                for (const auto& c : cases) {
                    for (const bool target : {false, true}) {
                        for (Filter filter : {Filter::point, Filter::linear}) {
                            auto picture = [&](Device& device) {
                                const Texture a = made(device, to, target, 5), b = made(device, from, false, 6);
                                device.copy(a, c.to, b, c.from, filter);
                                std::vector<uint8_t> all = all_of(device, a, to);
                                device.destroy(a);
                                device.destroy(b);
                                return all;
                            };
                            const std::string what = std::string("copied from ") + kNames[unsigned(from)] + ", " + c.what + (filter == Filter::linear ? ", smooth" : "") + (target ? ", to a target" : "");
                            CHECK(alike(Name(name, to, what), to, kWidth, picture(graphics), picture(software), 1));
                        }
                    }
                }
            }
            // Within one texture, where the two rectangles overlap.
            for (const Rect& where : {Rect{4, 3, 30, 18}, Rect{0, 0, 40, 24}}) {
                auto picture = [&](Device& device) {
                    const Texture a = made(device, to, true, 7);
                    device.copy(a, where, a, {1, 1, 30, 18}, Filter::point);
                    std::vector<uint8_t> all = all_of(device, a, to);
                    device.destroy(a);
                    return all;
                };
                CHECK(alike(Name(name, to, "copied to itself"), to, kWidth, picture(graphics), picture(software), where.width == 30 ? 0 : 1));
            }
        }
    });
}

// 24 bits of depth and 8 of stencil, every bit of them.
TEST_CASE(depth_words) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        const Format f = Format::depth;
        std::vector<uint8_t> words = noise(f, kWidth * kHeight, 8);
        const uint32_t ends[] = {0x00000000, 0x00FFFFFF, 0xFF000001, 0x80FFFFFE, 0x01800000, 0x7F7FFFFF};
        std::memcpy(words.data(), ends, sizeof ends);
        auto filled = [&](Device& device) {
            const Texture t = device.create_texture({kWidth, kHeight, 1, f, false});
            device.update_texture(t, 0, {}, words.data(), kWidth * 4);
            return t;
        };
        const Texture one = filled(graphics);
        CHECK(alike(Name(name, f, "in and out"), f, kWidth, all_of(graphics, one, f), words, 0));
        const std::vector<uint8_t> part = noise(f, 9 * 4, 9);
        graphics.update_texture(one, 0, {13, 17, 9, 4}, part.data(), 9 * 4);
        std::vector<uint8_t> all = words;
        for (uint32_t y = 0; y < 4; ++y) std::memcpy(&all[((17 + y) * kWidth + 13) * 4], &part[size_t(y) * 36], 36);
        CHECK(alike(Name(name, f, "a part replaced"), f, kWidth, all_of(graphics, one, f), all, 0));
        CHECK(alike(Name(name, f, "a part read"), f, 9, pixels_of(graphics, one, f, 0, 0, {13, 17, 9, 4}), part, 0));

        const struct { const char* what; Rect to, from; } cases[] = {{"all of it copied", {}, {}}, {"a part copied", {3, 2, 17, 9}, {20, 13, 17, 9}}, {"copied larger", {1, 1, 37, 20}, {5, 7, 11, 6}}, {"copied smaller", {30, 3, 7, 5}, {2, 1, 35, 22}}};
        for (const auto& c : cases) {
            auto picture = [&](Device& device) {
                const Texture to = made(device, f, false, 10), from = filled(device);
                device.copy(to, c.to, from, c.from, Filter::linear);
                std::vector<uint8_t> got = all_of(device, to, f);
                device.destroy(to);
                device.destroy(from);
                return got;
            };
            CHECK(alike(Name(name, f, c.what), f, kWidth, picture(graphics), picture(software), 0));
        }

        // What a draw left there, over what was there.
        ProgramBuilder b;
        b.output(b.value(1));
        const PixelProgram white = b.finish("white");
        auto picture = [&](Device& device) {
            const Texture t = filled(device);
            const Program program = device.create_program(white);
            PassDesc pass;
            pass.depth = t;
            const std::vector<Vertex> vertices = rectangle(5, 5, 21, 13);
            DrawDesc d;
            d.program = program;
            d.vertices = vertices;
            d.depth.test = d.depth.write = d.depth.stencil = true;
            d.depth.stencil_pass = StencilOp::invert;
            d.depth.stencil_depth_fail = StencilOp::increment;
            d.depth.stencil_write_mask = 0x3F;
            device.begin_pass(pass);
            device.draw(d);
            device.end_pass();
            std::vector<uint8_t> got = all_of(device, t, f);
            device.destroy(program);
            device.destroy(t);
            return got;
        };
        CHECK(alike(Name(name, f, "drawn to"), f, kWidth, picture(graphics), picture(software), 1));
    });
}

// Each draw sees a texture as it was when the draw was given, also when the texture changes three times in one frame and is itself what is drawn to.
TEST_CASE(changes_in_order) {
    on_every_renderer({}, [](Device& graphics, Device& software, const char* name) {
        ProgramBuilder b;
        b.output(b.fetch(0, b.mul(b.floor(b.mul(b.texcoord(), b.value(4))), b.value(1, 1, 0, 0))));
        const PixelProgram copy = b.finish("four texels");
        ProgramBuilder h;                                      // half of what is 8 pixels to the left
        h.output(h.mul(h.fetch(0, h.sub(h.mul(h.floor(h.position()), h.value(1, 1, 0, 0)), h.value(8, 0, 0, 0))), h.value(0.5f)));
        const PixelProgram echo = h.finish("echo");
        auto picture = [&](Device& device) {
            const Texture t = device.create_texture({kWidth, kHeight, 1, Format::rgba8, true}), texels = made(device, Format::rgba8, false, 11, 4, 4), memory = made(device, Format::rgba8, true, 12, 4, 4);
            const Program four = device.create_program(copy), left = device.create_program(echo);
            PassDesc pass;
            pass.color = t;
            pass.color_load = Load::clear;
            device.begin_pass(pass);
            auto draw = [&](Program p, Texture from, const std::vector<Vertex>& vertices) {
                DrawDesc d;
                d.program = p;
                d.vertices = vertices;
                d.textures[0] = from;
                device.draw(d);
            };
            draw(four, texels, rectangle(0, 0, 8, 8));
            device.update_texture(texels, 0, {}, noise(Format::rgba8, 16, 13).data(), 16);
            draw(four, texels, rectangle(0, 8, 8, 16));
            device.update_texture(texels, 0, {1, 1, 2, 2}, noise(Format::rgba8, 4, 14).data(), 8);
            draw(four, texels, rectangle(0, 16, 8, 24));
            draw(left, t, rectangle(8, 0, 16, 24));            // reads what it draws to: the picture as it is before this draw
            draw(left, t, rectangle(16, 0, 24, 24));
            device.end_pass();
            PassDesc second;
            second.color = memory;
            device.begin_pass(second);                         // a texture that is drawn to, then read, and drawn to again
            const std::vector<Vertex> whole = rectangle(0, 0, 20, 24);        // the left half of the target
            draw(four, texels, whole);
            device.end_pass();
            pass.color_load = Load::keep;
            device.begin_pass(pass);
            draw(four, memory, rectangle(24, 0, 32, 24));
            device.end_pass();
            device.copy(memory, {0, 0, 2, 4}, t, {0, 0, 2, 4}, Filter::point);
            device.begin_pass(pass);
            draw(four, memory, rectangle(32, 0, 40, 24));
            device.end_pass();
            std::vector<uint8_t> all = all_of(device, t, Format::rgba8);
            for (Texture gone : {t, texels, memory}) device.destroy(gone);
            for (Program gone : {four, left}) device.destroy(gone);
            return all;
        };
        CHECK(alike(Name(name, Format::rgba8, "changes in order"), Format::rgba8, kWidth, picture(graphics), picture(software), 1));
    });
}

TEST_MAIN_BEGIN
RUN(in_and_out);
if (renderers == 0) {
    std::printf("no renderer of bgfx starts here: skipped\n");
    status_ = 77;
} else {
    RUN(drawn_to);
    RUN(copies);
    RUN(depth_words);
    RUN(changes_in_order);
}
TEST_MAIN_END
