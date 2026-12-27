// The device of tests without a graphics card: it draws nothing and turns every call, with all its data, into a hash that is the same on every host. It keeps the bytes of the textures it is given, so
// that read_back returns what was uploaded, and complains (errors()) about calls that a real device would not take.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <map>

namespace nue::legacy::raster {

class NullDevice final : public Device {
public:
    struct Counts { uint32_t textures = 0, updates = 0, programs = 0, passes = 0, draws = 0, vertices = 0, copies = 0, read_backs = 0, presents = 0; };

    explicit NullDevice(bool read_target = false) { caps_.name = "null"; caps_.read_target = read_target; }

    uint64_t hash() const { return hash_; }
    void reset_hash() { hash_ = kStart; counts_ = {}; }
    const Counts& counts() const { return counts_; }
    const std::vector<std::string>& errors() const { return errors_; }
    // The last draw, its spans copied: tests look at the vertices and constants a layer made.
    struct LastDraw { DrawDesc desc; std::vector<Vertex> vertices; std::vector<uint32_t> indices; std::vector<Float4> constants; PixelProgram program; };
    const LastDraw& last_draw() const { return last_; }

    const Caps& caps() const override { return caps_; }
    Texture create_texture(const TextureDesc& desc) override;
    void update_texture(Texture texture, uint32_t level, Rect area, const void* pixels, uint32_t pitch) override;
    Program create_program(const PixelProgram& program) override;
    void destroy(Texture texture) override;
    void destroy(Program program) override;
    void begin_pass(const PassDesc& pass) override;
    void draw(const DrawDesc& draw) override;
    void end_pass() override;
    void copy(Texture to, Rect to_area, Texture from, Rect from_area, Filter filter) override;
    bool read_back(Texture texture, Rect area, void* pixels, uint32_t pitch) override;
    void present(Texture texture, const PresentDesc& desc) override;

private:
    static constexpr uint64_t kStart = 0xCBF29CE484222325ull;
    struct Kept { TextureDesc desc; std::vector<uint8_t> pixels; };              // level 0
    void bytes(const void* data, size_t count);
    void number(uint64_t value) { bytes(&value, sizeof value); }
    void real(float value) { bytes(&value, sizeof value); }
    void area(const Rect& r);
    void error(std::string text) { errors_.push_back(std::move(text)); }
    const Kept* find(Texture texture, const char* where);

    Caps caps_;
    uint64_t hash_ = kStart;
    Counts counts_;
    std::vector<std::string> errors_;
    std::map<uint32_t, Kept> textures_;
    std::map<uint32_t, PixelProgram> programs_;
    uint32_t next_ = 1;
    bool in_pass_ = false;
    LastDraw last_;
};

}  // namespace nue::legacy::raster
