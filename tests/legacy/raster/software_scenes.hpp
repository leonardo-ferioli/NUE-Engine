// Pictures that any raster::Device can draw, each with everything it needs: the CPU device's are the ones that others are compared with (raster/bgfx: at most `steps` of 8 bits apart, because a graphics card
// may calculate the last bits another way). None has an edge through the centre of a pixel or a colour half way between two steps on purpose.
// software_scenes.py beside this file draws the same pictures again, another way: whoever changes a scene changes it there too.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

namespace raster_test {

using namespace nue::legacy::raster;

struct Scene {
    const char* name;
    int steps;
    std::vector<uint8_t> (*draw)(Device& device);              // rgba8, kSceneSize x kSceneSize; empty when the device lacks something (Caps::read_target)
};
inline constexpr uint32_t kSceneSize = 64;

// The programs of the scenes, which are also what a translator of programs is tried on.
struct SceneProgram { PixelProgram program; uint8_t textures; bool reads_target; };

namespace scenes {

inline Vertex vertex(float x, float y, float z = 0, float w = 1) {      // in pixels, y downwards
    Vertex v;
    v.x = (x * 2 / kSceneSize - 1) * w;
    v.y = (1 - y * 2 / kSceneSize) * w;
    v.z = z * w;
    v.w = w;
    return v;
}
inline Vertex color(Vertex v, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { v.color0[0] = r, v.color0[1] = g, v.color0[2] = b, v.color0[3] = a; return v; }
inline Vertex texel(Vertex v, float s, float t) { v.s = s, v.t = t; return v; }

inline PixelProgram plain() {
    ProgramBuilder b;
    b.output(b.color0());
    return b.finish("plain");
}
inline PixelProgram modulated() {                                       // a texture and a colour, with fog and an alpha test
    ProgramBuilder b;
    const auto sampled = b.sample(0, b.texcoord());
    const auto lit = b.mul(sampled, b.color0());
    const auto visible = b.less(ProgramBuilder::alpha(lit), b.constant(0));
    b.discard(visible);
    const auto fogged = b.lerp(b.constant(1), lit, ProgramBuilder::alpha(b.texcoord()));
    b.output(b.join(fogged, lit));
    return b.finish("modulated");
}
inline PixelProgram palette() {                                         // 4-bit indices in 16-bit words, and their colours in the same memory
    ProgramBuilder b;
    const auto at = b.floor(b.texcoord());
    const auto u = ProgramBuilder::red(at), v = ProgramBuilder::green(at);
    const auto quarter = b.mul(u, b.value(0.25f));
    const auto column = b.floor(quarter);
    const auto first = b.select(b.value(1, 0, 0, 0), column, v);
    const auto place = b.mul(first, b.value(1, 1, 0, 0));
    const auto read = b.fetch(0, place);
    const auto scaled = b.mul(ProgramBuilder::red(read), b.value(65535));
    const auto word = b.round(scaled);
    const auto part = b.band(u, b.value(3));
    const auto shift = b.mul(part, b.value(4));
    const auto moved = b.shr(word, shift);
    const auto index = b.band(moved, b.value(15));
    const auto line = b.select(b.value(1, 0, 0, 0), index, b.constant(0));
    const auto entry = b.mul(line, b.value(1, 1, 0, 0));
    const auto found = b.fetch(0, entry);
    const auto color_scaled = b.mul(ProgramBuilder::red(found), b.value(65535));
    const auto color_word = b.round(color_scaled);
    const auto channels = b.shr(color_word, b.value(0, 5, 10, 15));
    const auto cut = b.band(channels, b.value(31, 31, 31, 1));
    b.output(b.div(cut, b.value(31, 31, 31, 1)));
    return b.finish("palette");
}
inline PixelProgram functions() {                                       // the elementary functions, where a small error does not show
    ProgramBuilder b;
    const auto p = b.mul(b.position(), b.value(1.0f / 32));
    const auto x = ProgramBuilder::red(p), y = ProgramBuilder::green(p);
    const auto power = b.exp2(b.sub(x, b.value(2)));
    const auto logarithm = b.log2(b.add(y, b.value(1)));
    const auto xx = b.mul(x, x);
    const auto length = b.sqrt(b.mad(y, y, xx));
    const auto grey = b.dot3(p, b.value(0.2f, 0.3f, 0, 0));
    const auto half = b.mul(length, b.value(0.33f));
    const auto low = b.select(b.value(1, 0, 0, 0), power, logarithm);
    const auto high = b.select(b.value(0, 0, 1, 0), half, grey);
    const auto lower_half = b.mul(low, b.value(1, 0.5f, 0, 0));
    const auto upper_half = b.mul(high, b.value(0, 0, 1, 1));
    b.output(b.clamp01(b.add(lower_half, upper_half)));
    return b.finish("functions");
}
inline PixelProgram twice_the_target() {                                // a blend that no blender has: 2 * source * target
    ProgramBuilder b;
    const auto product = b.mul(b.color0(), b.target());
    b.output(b.join(b.add(product, product), b.value(1)));
    return b.finish("twice the target");
}

struct Stage {                                                          // a target, a depth buffer, and the calls of a scene
    Device& device;
    Texture color, depth;
    std::vector<Program> programs;
    std::vector<Texture> textures;
    explicit Stage(Device& d) : device(d) {
        color = device.create_texture({kSceneSize, kSceneSize, 1, Format::rgba8, true});
        depth = device.create_texture({kSceneSize, kSceneSize, 1, Format::depth, true});
    }
    ~Stage() {
        for (Program p : programs) device.destroy(p);
        for (Texture t : textures) device.destroy(t);
        device.destroy(color);
        device.destroy(depth);
    }
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;
    Program program(const PixelProgram& p) { programs.push_back(device.create_program(p)); return programs.back(); }
    Texture texture(uint32_t width, uint32_t height, Format format, const void* pixels, uint32_t levels = 1) {
        const Texture made = device.create_texture({width, height, levels, format, false});
        textures.push_back(made);
        const uint8_t* from = static_cast<const uint8_t*>(pixels);
        for (uint32_t level = 0; level < levels; ++level) {
            const uint32_t w = width >> level ? width >> level : 1, h = height >> level ? height >> level : 1, pitch = w * bytes_per_pixel(format);
            device.update_texture(made, level, {}, from, pitch);
            from += size_t(pitch) * h;
        }
        return made;
    }
    void begin(Float4 clear) {
        PassDesc pass;
        pass.color = color;
        pass.depth = depth;
        pass.color_load = pass.depth_load = pass.stencil_load = Load::clear;
        pass.clear_color = clear;
        device.begin_pass(pass);
    }
    void draw(DrawDesc d, const std::vector<Vertex>& vertices) {
        d.vertices = vertices;
        device.draw(d);
    }
    std::vector<uint8_t> end() {
        device.end_pass();
        std::vector<uint8_t> pixels(size_t(kSceneSize) * kSceneSize * 4);
        if (!device.read_back(color, {}, pixels.data(), kSceneSize * 4)) pixels.clear();
        return pixels;
    }
};

// Shaded triangles, some behind others, a transparent one on top, a cut-out made with the stencil, lines and points.
inline std::vector<uint8_t> shapes(Device& device) {
    Stage stage(device);
    DrawDesc d;
    d.program = stage.program(plain());
    d.depth.test = d.depth.write = true;
    stage.begin({0.1f, 0.2f, 0.3f, 1});
    stage.draw(d, {color(vertex(4.3f, 3.1f, 0.2f), 255, 0, 0), color(vertex(60.2f, 20.4f, 0.8f), 0, 255, 0), color(vertex(10.7f, 58.9f, 0.5f), 0, 0, 255)});
    stage.draw(d, {color(vertex(50.1f, 2.2f, 0.4f), 250, 240, 10), color(vertex(58.3f, 60.6f, 0.4f), 10, 240, 250), color(vertex(2.4f, 30.3f, 0.4f), 240, 10, 250)});
    d.depth.write = false;
    d.blend.enable = true;
    d.blend.src = BlendFactor::src_alpha;
    d.blend.dst = BlendFactor::inv_src_alpha;
    d.blend.src_alpha = BlendFactor::one;
    d.blend.dst_alpha = BlendFactor::inv_src_alpha;
    stage.draw(d, {color(vertex(20.1f, 20.2f, 0.1f), 255, 255, 255, 40), color(vertex(63.3f, 33.1f, 0.1f), 255, 128, 0, 200), color(vertex(20.6f, 50.2f, 0.1f), 0, 0, 0, 120)});
    d.blend = {};
    d.blend.write_mask = 0;
    d.depth.test = false;
    d.depth.stencil = true;
    d.depth.stencil_reference = 3;
    d.depth.stencil_pass = StencilOp::replace;
    stage.draw(d, {vertex(40.2f, 40.1f), vertex(62.4f, 44.3f), vertex(44.8f, 62.7f)});
    d.blend.write_mask = 0x7;
    d.depth.stencil_compare = Compare::equal;
    d.depth.stencil_pass = StencilOp::keep;
    stage.draw(d, {color(vertex(30.2f, 45.3f), 9, 9, 9), color(vertex(64.4f, 40.2f), 90, 200, 90), color(vertex(60.3f, 64.4f), 200, 90, 90)});
    d.depth = {};
    d.blend = {};
    d.topology = Topology::lines;
    stage.draw(d, {color(vertex(2.5f, 60.5f), 255, 255, 255), color(vertex(30.5f, 60.5f), 255, 255, 255), color(vertex(33.5f, 5.5f), 0, 0, 0), color(vertex(33.5f, 25.5f), 255, 255, 0)});
    d.topology = Topology::points;
    stage.draw(d, {color(vertex(5.5f, 5.5f), 255, 0, 255), color(vertex(58.5f, 6.5f), 0, 255, 255)});
    return stage.end();
}

// A floor that goes away from the eye, with a texture and its smaller levels, colour, fog and an alpha test; and a sprite before it.
inline std::vector<uint8_t> floor_and_sprite(Device& device) {
    Stage stage(device);
    std::vector<uint8_t> board;
    for (uint32_t size = 32; size; size >>= 1) {
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const uint32_t cells = size >= 8 ? (x * 8 / size + y * 8 / size) & 1 : 2;
                const uint8_t shade = cells == 2 ? 140 : cells ? 230 : 50;
                for (int channel = 0; channel < 4; ++channel) board.push_back(channel == 3 ? 255 : uint8_t(shade - channel * 20));
            }
        }
    }
    DrawDesc d;
    d.program = stage.program(modulated());
    d.textures[0] = stage.texture(32, 32, Format::rgba8, board.data(), 6);
    d.samplers[0].min = d.samplers[0].mag = Filter::linear;
    d.samplers[0].mip = Filter::linear;
    d.samplers[0].mips = true;
    d.samplers[0].v = Wrap::mirror;
    const std::vector<Float4> constants = {Float4{0.5f, 0.5f, 0.5f, 0.5f}, Float4{0.55f, 0.65f, 0.8f, 1}};
    d.constants = constants;
    d.depth.test = d.depth.write = true;
    stage.begin({0.55f, 0.65f, 0.8f, 1});
    auto corner = [](float x, float y, float z, float w, float s, float t, float fog) {
        Vertex v = texel(color(vertex(x, y, z, w), 255, 230, 200), s, t);
        v.fog = fog;
        return v;
    };
    const Vertex left = corner(-20.3f, 64.2f, 0.1f, 1, 0, 0, 1), right = corner(84.3f, 64.2f, 0.1f, 1, 2, 0, 1), far_left = corner(20.2f, 24.3f, 0.9f, 6, 0, 5, 0.2f), far_right = corner(44.4f, 24.3f, 0.9f, 6, 2, 5, 0.2f);
    stage.draw(d, {left, far_left, right, right, far_left, far_right});
    std::vector<uint8_t> disc;
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) for (int channel = 0; channel < 4; ++channel) disc.push_back(channel == 3 ? ((2 * x - 15) * (2 * x - 15) + (2 * y - 15) * (2 * y - 15) < 200 ? 255 : 0) : uint8_t(x * 10 + channel * 40));
    d.textures[0] = stage.texture(16, 16, Format::rgba8, disc.data());
    d.samplers[0] = {};
    const Vertex a = corner(24.2f, 20.3f, 0.05f, 1, 0, 0, 1), b = corner(48.2f, 20.3f, 0.05f, 1, 1, 0, 1), c = corner(24.2f, 44.3f, 0.05f, 1, 0, 1, 1), e = corner(48.2f, 44.3f, 0.05f, 1, 1, 1, 1);
    stage.draw(d, {a, b, c, b, e, c});
    return stage.end();
}

// Indices of 4 bits and their palette in 16-bit memory.
inline std::vector<uint8_t> indexed(Device& device) {
    Stage stage(device);
    std::vector<uint16_t> memory(64 * 64);
    for (uint32_t y = 0; y < 63; ++y) for (uint32_t x = 0; x < 16; ++x) for (uint32_t n = 0; n < 4; ++n) memory[y * 64 + x] = uint16_t(memory[y * 64 + x] | (((x * 4 + n) / 5 + y / 3) & 15) << (4 * n));
    for (uint32_t n = 0; n < 16; ++n) memory[63 * 64 + n] = uint16_t(n * 2 | (31 - n) << 5 | (n * 7 & 31) << 10 | (n & 1) << 15);
    DrawDesc d;
    d.program = stage.program(palette());
    d.textures[0] = stage.texture(64, 64, Format::r16, memory.data());
    const std::vector<Float4> constants(1, Float4{63, 63, 63, 63});
    d.constants = constants;
    stage.begin({0, 0, 0, 1});
    const Vertex a = texel(vertex(0, 0), 0, 0), b = texel(vertex(64, 0), 64, 0), c = texel(vertex(0, 60), 0, 60), e = texel(vertex(64, 60), 64, 60);
    stage.draw(d, {a, b, c, b, e, c});
    return stage.end();
}

// Programs that use the elementary functions and every coordinate.
inline std::vector<uint8_t> curves(Device& device) {
    Stage stage(device);
    DrawDesc d;
    d.program = stage.program(functions());
    stage.begin({0, 0, 0, 0});
    stage.draw(d, {vertex(0, 0), vertex(128, 0), vertex(0, 128)});
    return stage.end();
}

// Reads the target: two rectangles, each multiplied with what is there.
inline std::vector<uint8_t> multiplied(Device& device) {
    if (!device.caps().read_target) return {};
    Stage stage(device);
    DrawDesc d;
    d.program = stage.program(plain());
    stage.begin({0.4f, 0.6f, 0.8f, 1});
    stage.draw(d, {color(vertex(0, 0), 200, 40, 10), color(vertex(64, 0), 20, 200, 10), color(vertex(0, 64), 90, 90, 200)});
    d.program = stage.program(twice_the_target());
    for (int n = 0; n < 2; ++n) {
        const float left = 8.0f + 20.0f * float(n), right = left + 28;
        const Vertex a = color(vertex(left, 10), 120, 130, 140), b = color(vertex(right, 10), 160, 90, 80), c = color(vertex(left, 50), 70, 180, 90), e = color(vertex(right, 50), 150, 150, 150);
        stage.draw(d, {a, b, c, b, e, c});
    }
    return stage.end();
}

}  // namespace scenes

inline const std::vector<Scene>& all_scenes() {
    static const std::vector<Scene> all = {{"shapes", 1, scenes::shapes}, {"floor and sprite", 2, scenes::floor_and_sprite}, {"indexed", 1, scenes::indexed}, {"curves", 1, scenes::curves}, {"multiplied", 1, scenes::multiplied}};
    return all;
}
inline std::vector<SceneProgram> scene_programs() {
    return {{scenes::plain(), 0, false}, {scenes::modulated(), 1, false}, {scenes::palette(), 1, false}, {scenes::functions(), 0, false}, {scenes::twice_the_target(), 0, true}};
}

// Of the pixels, to tell pictures apart in a test: FNV-1a over the bytes.
inline uint64_t picture_hash(const std::vector<uint8_t>& pixels) {
    uint64_t hash = 0xCBF29CE484222325ull;
    for (uint8_t byte : pixels) hash = (hash ^ byte) * 0x100000001B3ull;
    return hash;
}

}  // namespace raster_test
