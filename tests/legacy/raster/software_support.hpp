// What the tests of the CPU device share: a device that gives every call to two (the one that draws, and the null device, which says whether a graphics card would take the call), and a target to draw on.
#pragma once

#include "nue_legacy/raster/null.hpp"
#include "nue_legacy/raster/software.hpp"
#include "nue_test.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

namespace raster_test {

using namespace nue::legacy::raster;

class Both final : public Device {
public:
    explicit Both(Presented presented = nullptr, void* user = nullptr) : drawing_(create_software_device(presented, user)), null_(true) {}
    ~Both() override {
        for (const std::string& error : null_.errors()) std::printf("  null device: %s\n", error.c_str());
        CHECK(null_.errors().empty());
    }
    const NullDevice& null() const { return null_; }

    const Caps& caps() const override { return drawing_->caps(); }
    Texture create_texture(const TextureDesc& desc) override {
        const Texture made = drawing_->create_texture(desc);
        textures_[made.id] = null_.create_texture(desc);
        CHECK(bool(made) == bool(textures_[made.id]));
        return made;
    }
    void update_texture(Texture t, uint32_t level, Rect area, const void* pixels, uint32_t pitch) override {
        drawing_->update_texture(t, level, area, pixels, pitch);
        null_.update_texture(other(t), level, area, pixels, pitch);
    }
    Program create_program(const PixelProgram& program) override {
        const Program made = drawing_->create_program(program);
        programs_[made.id] = null_.create_program(program);
        CHECK(bool(made));
        return made;
    }
    void destroy(Texture t) override { drawing_->destroy(t); null_.destroy(other(t)); }
    void destroy(Program p) override { drawing_->destroy(p); null_.destroy(programs_[p.id]); }
    void begin_pass(const PassDesc& pass) override {
        drawing_->begin_pass(pass);
        PassDesc p = pass;
        p.color = other(pass.color);
        p.depth = other(pass.depth);
        null_.begin_pass(p);
    }
    void draw(const DrawDesc& draw) override {
        drawing_->draw(draw);
        DrawDesc d = draw;
        d.program = programs_[draw.program.id];
        for (Texture& t : d.textures) t = other(t);
        null_.draw(d);
    }
    void end_pass() override { drawing_->end_pass(); null_.end_pass(); }
    void copy(Texture to, Rect to_area, Texture from, Rect from_area, Filter filter) override {
        drawing_->copy(to, to_area, from, from_area, filter);
        null_.copy(other(to), to_area, other(from), from_area, filter);
    }
    bool read_back(Texture t, Rect area, void* pixels, uint32_t pitch) override {
        std::vector<uint8_t> unused(size_t(pitch) * 4096);
        null_.read_back(other(t), area, unused.data(), pitch);
        return drawing_->read_back(t, area, pixels, pitch);
    }
    void present(Texture t, const PresentDesc& desc) override { drawing_->present(t, desc); null_.present(other(t), desc); }

private:
    Texture other(Texture t) { return t ? textures_[t.id] : Texture{}; }
    std::unique_ptr<Device> drawing_;
    NullDevice null_;
    std::map<uint32_t, Texture> textures_;
    std::map<uint32_t, Program> programs_;
};

struct Rgba {
    int r = 0, g = 0, b = 0, a = 0;
    friend bool operator==(const Rgba&, const Rgba&) = default;
};
inline bool close(const Rgba& x, const Rgba& y, int steps) { return std::abs(x.r - y.r) <= steps && std::abs(x.g - y.g) <= steps && std::abs(x.b - y.b) <= steps && std::abs(x.a - y.a) <= steps; }

// A vertex at a place of a picture of width x height pixels, y from the top: what the layer of a 2D chip calculates.
inline Vertex at_pixel(float x, float y, uint32_t width, uint32_t height, float z = 0) {
    Vertex v;
    v.x = x * 2 / float(width) - 1;
    v.y = 1 - y * 2 / float(height);
    v.z = z;
    return v;
}
inline Vertex colored(Vertex v, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    v.color0[0] = r;
    v.color0[1] = g;
    v.color0[2] = b;
    v.color0[3] = a;
    return v;
}
inline Vertex textured(Vertex v, float s, float t) {
    v.s = s;
    v.t = t;
    return v;
}

// A device with a target, a depth buffer and the program that gives the vertices' colour. Each draw is a pass of its own that keeps what is there.
struct Canvas {
    uint32_t width, height;
    Format format;
    Both device;
    Texture color, depth;
    Program plain;

    Canvas(uint32_t w, uint32_t h, Format f = Format::rgba8) : width(w), height(h), format(f) {
        color = device.create_texture({w, h, 1, f, true});
        depth = device.create_texture({w, h, 1, Format::depth, true});
        ProgramBuilder b;
        b.output(b.color0());
        plain = device.create_program(b.finish("plain"));
        clear();
    }
    Program program(ProgramBuilder& b, const char* name) { return device.create_program(b.finish(name)); }
    Vertex at(float x, float y, float z = 0) const { return at_pixel(x, y, width, height, z); }

    void clear(Float4 value = {}, float clear_depth = 1, uint8_t clear_stencil = 0) {
        PassDesc pass;
        pass.color = color;
        pass.depth = depth;
        pass.color_load = pass.depth_load = pass.stencil_load = Load::clear;
        pass.clear_color = value;
        pass.clear_depth = clear_depth;
        pass.clear_stencil = clear_stencil;
        device.begin_pass(pass);
        device.end_pass();
    }
    void draw(DrawDesc d, const std::vector<Vertex>& vertices) {
        if (!d.program) d.program = plain;
        d.vertices = vertices;
        PassDesc pass;
        pass.color = color;
        pass.depth = depth;
        device.begin_pass(pass);
        device.draw(d);
        device.end_pass();
    }
    // Two triangles from (left, top) to (right, bottom), with s and t from 0 to 1 across and down.
    std::vector<Vertex> rectangle(float left, float top, float right, float bottom, float z = 0) const {
        const Vertex a = textured(at(left, top, z), 0, 0), b = textured(at(right, top, z), 1, 0), c = textured(at(left, bottom, z), 0, 1), e = textured(at(right, bottom, z), 1, 1);
        return {a, b, c, b, e, c};
    }
    std::vector<Vertex> rectangle_of(uint8_t r, uint8_t g, uint8_t b, uint8_t a, float z = 0) const {
        std::vector<Vertex> all = rectangle(0, 0, float(width), float(height), z);
        for (Vertex& v : all) v = colored(v, r, g, b, a);
        return all;
    }

    std::vector<uint8_t> bytes(Texture t, Format f) {
        const uint32_t pitch = width * bytes_per_pixel(f);
        std::vector<uint8_t> all(size_t(pitch) * height);
        CHECK(device.read_back(t, {}, all.data(), pitch));
        return all;
    }
    Rgba pixel(uint32_t x, uint32_t y) {                       // of an rgba8 target
        const std::vector<uint8_t> all = bytes(color, format);
        const uint8_t* p = all.data() + (size_t(y) * width + x) * 4;
        return {p[0], p[1], p[2], p[3]};
    }
    std::vector<int> reds() {                                  // of an rgba8 target
        const std::vector<uint8_t> all = bytes(color, format);
        std::vector<int> red;
        for (size_t i = 0; i < all.size(); i += 4) red.push_back(all[i]);
        return red;
    }
    uint32_t depth_word(uint32_t x, uint32_t y) {
        const std::vector<uint8_t> all = bytes(depth, Format::depth);
        uint32_t word;
        std::memcpy(&word, all.data() + (size_t(y) * width + x) * 4, 4);
        return word;
    }
};

// The value of half precision, from its definition.
inline double half_value(uint16_t bits) {
    const int exponent = bits >> 10 & 31, part = bits & 0x3FF;
    const double size = exponent == 31 ? (part ? NAN : INFINITY) : exponent ? std::ldexp(1024 + part, exponent - 25) : std::ldexp(part, -24);
    return (bits & 0x8000) ? -size : size;
}

// Numbers that are the same in every run.
struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return uint32_t(state >> 32);
    }
    float between(float low, float high) { return low + (high - low) * float(next() >> 8) / 16777216.0f; }
};

}  // namespace raster_test
