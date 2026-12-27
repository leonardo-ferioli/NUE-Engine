// Textures of the CPU device: how each format reads, wrapping and filtering against the definition, levels read on purpose, copies, reading back, and what present() hands over.
#include "software_support.hpp"

#include <algorithm>

using namespace raster_test;

static const Format kColors[] = {Format::rgba8, Format::rgb5a1, Format::r8, Format::r16, Format::rgba16f};

// The four channels of a texel, from the description of the formats in types.hpp.
static std::vector<double> means(Format format, const uint8_t* p) {
    const uint32_t word = format == Format::r8 ? p[0] : p[0] | p[1] << 8;
    switch (format) {
        case Format::rgba8: return {p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, p[3] / 255.0};
        case Format::rgb5a1: return {(word & 31) / 31.0, (word >> 5 & 31) / 31.0, (word >> 10 & 31) / 31.0, double(word >> 15)};
        case Format::r8: return {word / 255.0, 0, 0, 1};
        case Format::r16: return {word / 65535.0, 0, 0, 1};
        default: {
            std::vector<double> all;
            for (int n = 0; n < 4; ++n) all.push_back(half_value(uint16_t(p[2 * n] | p[2 * n + 1] << 8)));
            return all;
        }
    }
}

TEST_CASE(every_format_reads) {
    Random random;
    for (Format format : kColors) {
        const uint32_t size = bytes_per_pixel(format);
        std::vector<uint8_t> pixels(8 * 8 * size);
        for (uint8_t& byte : pixels) byte = uint8_t(random.next());
        if (format == Format::rgba16f) for (size_t n = 1; n < pixels.size(); n += 2) pixels[n] = uint8_t(0x30 + (pixels[n] & 7));              // from 1/8 to 1/2
        Canvas c(8, 8);
        const Texture texture = c.device.create_texture({8, 8, 1, format, false});
        c.device.update_texture(texture, 0, {}, pixels.data(), 8 * size);
        ProgramBuilder b;
        b.output(b.sample(0, b.texcoord()));
        DrawDesc d;
        d.program = c.program(b, "sample");
        d.textures[0] = texture;
        c.draw(d, c.rectangle(0, 0, 8, 8));
        const std::vector<uint8_t> drawn = c.bytes(c.color, Format::rgba8);
        for (size_t n = 0; n < 64; ++n) {
            const std::vector<double> expected = means(format, &pixels[n * size]);
            for (size_t channel = 0; channel < 4; ++channel) CHECK_NEAR(drawn[n * 4 + channel], expected[channel] * 255, 0.501);
        }
    }
}

// A texel of a row that goes on in the way `wrap` says, by walking: the definition, not a formula.
static int walked(int i, int count, Wrap wrap) {
    if (wrap == Wrap::clamp) return std::min(std::max(i, 0), count - 1);
    int at = 0, step = 1;
    for (int n = 0; n != i; n += i > 0 ? 1 : -1) {
        const int forward = i > 0 ? step : -step;
        if (wrap == Wrap::repeat) at = (at + (i > 0 ? 1 : count - 1)) % count;
        else if (at + forward < 0 || at + forward >= count) step = -step;                    // the mirror stands between two texels: the same one again, then back
        else at += forward;
    }
    return at;
}

TEST_CASE(wrapping_and_filtering) {
    CHECK_EQ(walked(5, 4, Wrap::repeat), 1);
    CHECK_EQ(walked(-1, 4, Wrap::repeat), 3);
    CHECK_EQ(walked(4, 4, Wrap::mirror), 3);
    CHECK_EQ(walked(-1, 4, Wrap::mirror), 0);
    CHECK_EQ(walked(-2, 4, Wrap::mirror), 1);
    CHECK_EQ(walked(9, 4, Wrap::mirror), 1);
    // 5 x 3 texels, seen from -2.3 to 3.1 of the picture's width: not a power of two, and every border several times.
    Random random;
    std::vector<uint16_t> texels(15);
    for (uint16_t& t : texels) t = uint16_t(random.next());
    Canvas c(48, 48, Format::r16);
    const Texture texture = c.device.create_texture({5, 3, 1, Format::r16, false});
    c.device.update_texture(texture, 0, {}, texels.data(), 10);
    ProgramBuilder b;
    b.output(b.sample(3, b.texcoord()));
    DrawDesc d;
    d.program = c.program(b, "sample");
    d.textures[3] = texture;
    std::vector<Vertex> v = c.rectangle(0, 0, 48, 48);
    for (Vertex& each : v) each.s = each.s * 5.4f - 2.3f, each.t = each.t * 5.4f - 2.3f;
    for (Wrap u_wrap : {Wrap::repeat, Wrap::mirror, Wrap::clamp}) {
        for (Wrap v_wrap : {Wrap::repeat, Wrap::mirror, Wrap::clamp}) {
            for (Filter filter : {Filter::point, Filter::linear}) {
                d.samplers[3].min = d.samplers[3].mag = filter;
                d.samplers[3].u = u_wrap;
                d.samplers[3].v = v_wrap;
                c.draw(d, v);
                const std::vector<uint8_t> drawn = c.bytes(c.color, Format::r16);
                int wrong = 0;
                for (int y = 0; y < 48; ++y) {
                    for (int x = 0; x < 48; ++x) {
                        const double at_u = ((x + 0.5) / 48 * 5.4 - 2.3) * 5, at_v = ((y + 0.5) / 48 * 5.4 - 2.3) * 3;
                        auto texel = [&](double column, double row) { return double(texels[size_t(walked(int(row), 3, v_wrap) * 5 + walked(int(column), 5, u_wrap))]); };
                        double expected;
                        if (filter == Filter::point) {
                            if (std::fabs(at_u - std::round(at_u)) < 1e-4 || std::fabs(at_v - std::round(at_v)) < 1e-4) continue;             // on the border of two texels the last bit of a float decides
                            expected = texel(std::floor(at_u), std::floor(at_v));
                        } else {
                            const double left = std::floor(at_u - 0.5), top = std::floor(at_v - 0.5), right = at_u - 0.5 - left, below = at_v - 0.5 - top;
                            expected = (texel(left, top) * (1 - right) + texel(left + 1, top) * right) * (1 - below) + (texel(left, top + 1) * (1 - right) + texel(left + 1, top + 1) * right) * below;
                        }
                        const size_t n = size_t(y * 48 + x) * 2;
                        wrong += std::fabs((drawn[n] | drawn[n + 1] << 8) - expected) > 2;
                    }
                }
                CHECK_EQ(wrong, 0);
            }
        }
    }
}

TEST_CASE(coordinates_that_are_none) {
    // NaN, infinity and numbers too large for a texel are the first one, or with clamp the last. What matters is that nothing is read beyond the texture.
    Canvas c(1, 1);
    const Texture texture = c.device.create_texture({3, 3, 1, Format::r8, false});
    const uint8_t pixels[9] = {10, 20, 30, 40, 50, 60, 70, 80, 90};
    c.device.update_texture(texture, 0, {}, pixels, 3);
    for (Op op : {Op::sample, Op::sample_level, Op::fetch}) {
        for (float at : {float(NAN), float(INFINITY), -float(INFINITY), 3e38f, -3e38f}) {
            for (Wrap wrap : {Wrap::repeat, Wrap::mirror, Wrap::clamp}) {
                ProgramBuilder b;
                const auto where = b.value(at, at, op == Op::sample_level ? at : 0, 0);
                b.output(op == Op::sample ? b.sample(0, where) : op == Op::fetch ? b.fetch(0, where) : b.sample_level(0, where));
                DrawDesc d;
                d.program = c.program(b, "nowhere");
                d.textures[0] = texture;
                d.samplers[0].u = d.samplers[0].v = wrap;
                c.draw(d, c.rectangle(0, 0, 1, 1));
                CHECK_EQ(c.pixel(0, 0).r, op == Op::fetch ? 0 : wrap == Wrap::clamp && at > 0 ? 90 : 10);
            }
        }
    }
}

TEST_CASE(levels_on_purpose) {
    // sample_level and fetch, on a texture of 4 x 2 whose levels are 4 x 2, 2 x 1 and 1 x 1.
    Canvas c(1, 1);
    const Texture texture = c.device.create_texture({4, 2, 3, Format::r8, false});
    const uint8_t first[8] = {1, 2, 3, 4, 5, 6, 7, 8}, second[2] = {100, 200}, third[1] = {50};
    c.device.update_texture(texture, 0, {}, first, 4);
    c.device.update_texture(texture, 1, {}, second, 2);
    c.device.update_texture(texture, 2, {}, third, 1);
    DrawDesc d;
    d.textures[0] = texture;
    d.samplers[0].mips = true;
    auto red = [&](bool fetch, float x, float y, float level) {
        ProgramBuilder b;
        const auto where = b.value(x, y, level, 0);
        b.output(fetch ? b.fetch(0, where) : b.sample_level(0, where));
        d.program = c.program(b, "level");
        c.draw(d, c.rectangle(0, 0, 1, 1));
        return c.pixel(0, 0).r;
    };
    CHECK_EQ(red(true, 2, 1, 0), 7);
    CHECK_EQ(red(true, 1.4f, 0.4f, 0), 2);                       // to the nearest
    CHECK_EQ(red(true, 1, 0, 1), 200);
    CHECK_EQ(red(true, 0, 0, 2), 50);
    for (const Float4& outside : {Float4{4, 0, 0, 0}, Float4{0, 2, 0, 0}, Float4{-1, 0, 0, 0}, Float4{0, 0, 3, 0}, Float4{2, 0, 1, 0}, Float4{0, 0, -1, 0}}) CHECK_EQ(red(true, outside.x, outside.y, outside.z), 0);
    CHECK_EQ(red(false, 0.6f, 0.75f, 0), 7);
    CHECK_EQ(red(false, 0.6f, 0.75f, 1), 200);
    CHECK_EQ(red(false, 0.6f, 0.75f, 9), 50);
    CHECK_EQ(red(false, 0.1f, 0.1f, 1.4f), 100);
    d.samplers[0].mip = Filter::linear;
    CHECK_NEAR(red(false, 0.1f, 0.1f, 1.4f), 100 * 0.6 + 50 * 0.4, 0.501);
    d.samplers[0].mips = false;
    CHECK_EQ(red(false, 0.1f, 0.1f, 2), 1);
}

TEST_CASE(parts_of_a_texture) {
    Canvas c(4, 4);
    std::vector<uint8_t> all(64, 7);
    c.device.update_texture(c.color, 0, {}, all.data(), 16);
    const uint8_t part[] = {1, 1, 1, 1, 2, 2, 2, 2, 99, 99, 3, 3, 3, 3, 4, 4, 4, 4};                         // rows of 10 bytes, two of them nobody's
    c.device.update_texture(c.color, 0, {1, 2, 2, 2}, part, 10);
    CHECK(c.reds() == (std::vector<int>{7, 7, 7, 7, 7, 7, 7, 7, 7, 1, 2, 7, 7, 3, 4, 7}));
    std::vector<uint8_t> back(2 * 20, 0);
    CHECK(c.device.read_back(c.color, {2, 2, 2, 2}, back.data(), 20));
    CHECK(back[0] == 2 && back[4] == 7 && back[8] == 0 && back[20] == 4 && back[24] == 7 && back[28] == 0);
}

TEST_CASE(copies) {
    Canvas c(4, 4);
    std::vector<uint8_t> pixels(64);
    for (size_t n = 0; n < 16; ++n) for (size_t channel = 0; channel < 4; ++channel) pixels[n * 4 + channel] = uint8_t(n * 10);
    const Texture from = c.device.create_texture({4, 4, 1, Format::rgba8, false});
    c.device.update_texture(from, 0, {}, pixels.data(), 16);
    c.device.copy(c.color, {}, from, {}, Filter::point);
    CHECK(c.bytes(c.color, Format::rgba8) == pixels);
    // Within a texture, onto itself, one row down and one column to the right.
    c.device.copy(c.color, {1, 1, 3, 3}, c.color, {0, 0, 3, 3}, Filter::point);
    CHECK(c.reds() == (std::vector<int>{0, 10, 20, 30, 40, 0, 10, 20, 80, 40, 50, 60, 120, 80, 90, 100}));
    // Larger by whole numbers: each texel becomes a block. Smaller: the texel at the centre.
    c.device.copy(c.color, {}, from, {1, 1, 2, 2}, Filter::point);
    CHECK(c.reds() == (std::vector<int>{50, 50, 60, 60, 50, 50, 60, 60, 90, 90, 100, 100, 90, 90, 100, 100}));
    c.clear();
    c.device.copy(c.color, {0, 0, 2, 1}, from, {}, Filter::point);                                          // centres at (1, 2) and (3, 2)
    CHECK(c.reds()[0] == 90 && c.reds()[1] == 110 && c.reds()[2] == 0);
    // Mixed: half of the size is the mean of four; larger, the border does not bring in what lies outside of the rectangle.
    c.device.copy(c.color, {0, 0, 2, 2}, from, {}, Filter::linear);
    CHECK_EQ(c.reds()[0], 25);                                                                              // (0 + 10 + 40 + 50) / 4
    CHECK_EQ(c.reds()[5], 125);                                                                             // (100 + 110 + 140 + 150) / 4
    c.device.copy(c.color, {}, from, {1, 1, 2, 1}, Filter::linear);                                         // 50 and 60, at 0.5 and 1.5 of 4 pixels: 0.25 0.75 1.25 1.75
    CHECK(c.reds()[0] == 50 && std::abs(c.reds()[1] - 52) <= 1 && std::abs(c.reds()[2] - 57) <= 1 && c.reds()[3] == 60);
    // Into another format.
    const Texture small_words = c.device.create_texture({4, 4, 1, Format::rgb5a1, true});
    c.device.copy(small_words, {}, from, {}, Filter::point);
    uint16_t words[16];
    CHECK(c.device.read_back(small_words, {}, words, 8));
    CHECK_EQ(int(words[15]), 18 | 18 << 5 | 18 << 10 | 1 << 15);                                            // 150 / 255 * 31 = 18.2; 150 / 255 is nearer to 1
    // Depth and stencil go together.
    c.clear({}, 0.5f, 7);
    const Texture other = c.device.create_texture({4, 4, 1, Format::depth, false});
    c.device.copy(other, {}, c.depth, {}, Filter::linear);
    c.clear({}, 0, 0);
    c.device.copy(c.depth, {0, 0, 2, 2}, other, {}, Filter::linear);
    CHECK_EQ(c.depth_word(1, 1), 0x07800000u);
    CHECK_EQ(c.depth_word(2, 2), 0u);
}

struct Shown { uint32_t width = 0, height = 0; int frames = 0; std::vector<uint8_t> pixels; };
static void show(void* user, uint32_t width, uint32_t height, const uint8_t* rgba) {
    Shown& shown = *static_cast<Shown*>(user);
    shown.width = width;
    shown.height = height;
    ++shown.frames;
    shown.pixels.assign(rgba, rgba + size_t(width) * height * 4);
}

TEST_CASE(presents) {
    Shown shown;
    Both device(show, &shown);
    const Texture picture = device.create_texture({3, 2, 1, Format::rgb5a1, false});
    const uint16_t words[6] = {0x001F, 0x03E0, 0x7C00, 0x801F, 0xFFFF, 0x0010};
    device.update_texture(picture, 0, {}, words, 6);
    device.present(picture, {});
    CHECK(shown.width == 3 && shown.height == 2 && shown.frames == 1);
    CHECK(shown.pixels == (std::vector<uint8_t>{255, 0, 0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 132, 0, 0, 0}));       // 16 / 31 * 255 = 131.6
    PresentDesc part;
    part.source = {1, 0, 1, 2};
    device.present(picture, part);
    CHECK(shown.width == 1 && shown.height == 2 && shown.frames == 2);
    CHECK(shown.pixels == (std::vector<uint8_t>{0, 255, 0, 0, 255, 255, 255, 255}));
}

TEST_CASE(refusals) {
    // Calls that no device takes do nothing: here without the null device, which would report each of them.
    int frames = 0;
    const std::unique_ptr<Device> device = create_software_device([](void* user, uint32_t, uint32_t, const uint8_t*) { ++*static_cast<int*>(user); }, &frames);
    CHECK(!device->create_texture({0, 4, 1, Format::rgba8, false}));
    CHECK(!device->create_texture({device->caps().max_texture_size + 1, 4, 1, Format::rgba8, false}));
    CHECK(!device->create_texture({4, 4, 4, Format::rgba8, false}));                                        // 4, 2, 1: there is no fourth
    CHECK(!device->create_texture({4, 4, 0, Format::rgba8, false}));
    CHECK(!device->create_program(PixelProgram{}));                                                         // its colour is an immediate that is not there
    const Texture texture = device->create_texture({2, 2, 1, Format::rgba8, false}), target = device->create_texture({2, 2, 1, Format::rgba8, true}), depth = device->create_texture({4, 4, 1, Format::depth, false});
    uint8_t pixels[64];
    std::fill(std::begin(pixels), std::end(pixels), uint8_t(9));
    device->update_texture(texture, 0, {}, pixels, 8);
    device->update_texture(texture, 0, {1, 1, 2, 1}, pixels, 8);
    device->update_texture(texture, 1, {}, pixels, 8);
    device->update_texture(texture, 0, {-1, 0, 1, 1}, pixels, 8);
    CHECK(!device->read_back(texture, {0, 0, 3, 1}, pixels, 12));
    CHECK(!device->read_back(Texture{99}, {}, pixels, 8));
    device->copy(target, {}, depth, {}, Filter::point);
    device->copy(target, {0, 0, 3, 3}, texture, {}, Filter::point);
    device->present(depth, {});
    CHECK_EQ(frames, 0);
    ProgramBuilder b;
    b.output(b.color0());
    DrawDesc d;
    d.program = device->create_program(b.finish("plain"));
    const std::vector<Vertex> v = {at_pixel(0, 0, 1, 1), at_pixel(2, 0, 1, 1), at_pixel(0, 2, 1, 1)};
    const std::vector<uint32_t> beyond = {0, 1, 3};
    d.vertices = v;
    device->draw(d);                                                                                        // outside of a pass
    auto first_byte = [&](Texture color, Texture with_depth) {
        PassDesc clear;
        clear.color = target;
        clear.color_load = Load::clear;
        device->begin_pass(clear);
        device->end_pass();
        PassDesc pass;
        pass.color = color;
        pass.depth = with_depth;
        device->begin_pass(pass);
        device->draw(d);
        device->end_pass();
        CHECK(device->read_back(target, {}, pixels, 8));
        return int(pixels[0]);
    };
    CHECK_EQ(first_byte(target, {}), 255);
    CHECK_EQ(first_byte(target, depth), 0);                                                                 // sizes that do not agree
    CHECK_EQ(first_byte(target, texture), 0);                                                               // not a depth buffer
    CHECK_EQ(first_byte(texture, {}), 0);
    CHECK(device->read_back(texture, {}, pixels, 8) && pixels[0] == 9);                                     // not made to be drawn to
    d.indices = beyond;
    CHECK_EQ(first_byte(target, {}), 0);
    d.indices = {};
    d.viewport = {40000, 0, 2, 2};
    CHECK_EQ(first_byte(target, {}), 0);
    d.viewport = {};
    device->destroy(target);
    device->destroy(target);
    device->destroy(d.program);
    device->destroy(d.program);
}

TEST_CASE(what_nobody_wrote) {
    // A new texture, and an attachment after Load::discard, hold a pattern that is no picture: a layer that counts on zeros is found out here.
    const std::unique_ptr<Device> device = create_software_device();
    const Texture target = device->create_texture({2, 1, 1, Format::rgba8, true});
    uint8_t pixels[8] = {};
    CHECK(device->read_back(target, {}, pixels, 8));
    CHECK(std::all_of(std::begin(pixels), std::end(pixels), [](uint8_t byte) { return byte == 0xCD; }));
    PassDesc pass;
    pass.color = target;
    pass.color_load = Load::clear;
    device->begin_pass(pass);
    device->end_pass();
    pass.color_load = Load::discard;
    device->begin_pass(pass);
    device->end_pass();
    CHECK(device->read_back(target, {}, pixels, 8));
    CHECK(pixels[0] == 0xCD && pixels[7] == 0xCD);
}

TEST_MAIN_BEGIN
RUN(every_format_reads);
RUN(wrapping_and_filtering);
RUN(coordinates_that_are_none);
RUN(levels_on_purpose);
RUN(parts_of_a_texture);
RUN(copies);
RUN(presents);
RUN(refusals);
RUN(what_nobody_wrote);
TEST_MAIN_END
