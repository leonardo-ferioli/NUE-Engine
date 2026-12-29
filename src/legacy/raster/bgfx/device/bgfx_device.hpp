// raster::Device over bgfx. One class, in files by subject:
//
//   bgfx_device.cpp   what exists, and the pass that is open
//   draw.cpp          a draw, a layer's or the device's own
//   update.cpp        pixels from memory, and pixels back to it
//   copy.cpp          from one texture to another, and to the window
//   depth_words.cpp   depth and stencil as numbers in a colour texture, and back: bgfx copies and reads a depth buffer only whole, or not at all
#pragma once

#include "formats.hpp"
#include "frame.hpp"
#include "geometry.hpp"
#include "own_programs.hpp"
#include "programs.hpp"
#include "state.hpp"
#include "textures.hpp"

#include <memory>
#include <set>
#include <string>
#include <vector>

namespace nue::legacy::raster::gpu {

class BgfxDevice final : public Device {
public:
    static std::unique_ptr<BgfxDevice> start(const BgfxOptions& options, std::string& error);
    ~BgfxDevice() override;

    const Caps& caps() const override { return caps_; }
    void resize(uint32_t width, uint32_t height) { frame_->resize(width, height); }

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
    BgfxDevice() = default;

    // ---- what a draw reads: a texture as bgfx has it, and how large it is for `fetch`
    struct Bound {
        bgfx::TextureHandle handle = BGFX_INVALID_HANDLE;
        uint32_t flags = 0;
        bool mips = false;
        float width = 0, height = 0, levels = 0;
    };
    struct Reads {
        Bound textures[spirv::kStages];
        Image* copied[spirv::kStages] = {};                               // of these a copy is read, as they are after everything drawn so far
    };
    struct Place { Target target; bool color = true, depth = false, window = false; };        // what the target consists of
    bool submit(const Place& to, const DrawDesc& desc, const Primitives& primitives, uint32_t program, Reads& reads);
    // The device's own draw: a rectangle of the target, filled by a program.
    struct Fill {
        uint32_t program = 0;
        Rect area;                                                        // empty: all of it
        Bound source;                                                     // texture 0
        Float4 constants[3];
        Blend blend;
        Depth depth;
    };
    bool fill(const Place& to, const Fill& f);
    uint32_t own(Own which);                                              // the device's own programs, made when they are first needed
    static Bound all_of(bgfx::TextureHandle handle, uint32_t width, uint32_t height) { return {handle, BGFX_SAMPLER_UVW_CLAMP | BGFX_SAMPLER_POINT, false, float(width), float(height), 1}; }

    ClipSpace clip_space(const Place& to) const;
    // Room must have been made for a copy. `next`: what is drawn to after it, when that is known.
    void blit(const Target& next, bgfx::TextureHandle to, uint32_t to_level, int32_t x, int32_t y, bgfx::TextureHandle from, const Rect& area);
    void clear(const PassDesc& pass);

    // ---- copy.cpp
    void copy_same(Image& to, const Rect& to_area, Image& from, const Rect& from_area);
    void copy_stretched(Image& to, const Rect& to_area, Image& from, const Rect& from_area, Filter filter);

    // ---- depth_words.cpp. The words are as in raster/surfaces: the depth in the low 24 bits, the stencil in the high 8, as the bytes of an rgba8 texture as large as the depth buffer (or larger)
    Textures::Scratch words_of(Image& depth, const Rect& area);
    void depth_from_words(Image& depth, const Rect& area, const Bound& words, const Rect& from);
    bool keeps_depth_words();                                             // whether they come back as they went in

    Image* find(Texture texture, const char* where);
    static bool settle(Rect& r, uint32_t width, uint32_t height);        // an empty rectangle is all of it. False when it does not lie inside
    static uint32_t extent(uint32_t size, uint32_t level) { return size >> level ? size >> level : 1; }
    void complain(const std::string& text);
    void begin_operation() { textures_->begin_operation(frame_->now(), scratch_limit_); }

    Caps caps_;
    std::string name_;
    std::unique_ptr<Frame> frame_;                                        // first here, last to go: the others give their handles back before bgfx stops
    Formats formats_;
    std::unique_ptr<Textures> textures_;
    std::unique_ptr<Programs> programs_;
    bgfx::VertexLayout layout_;
    uint32_t scratch_limit_ = 0;
    uint32_t own_[unsigned(Own::count)] = {};
    std::set<std::string> said_;

    struct Pass {
        bool open = false, usable = false;
        uint32_t color = 0, depth = 0;                                    // textures
        Place place;
    } pass_;

    std::vector<uint32_t> indices_;                                       // kept from draw to draw, for their memory
    std::vector<Float4> block_;
    std::vector<uint8_t> read_;
};

}  // namespace nue::legacy::raster::gpu
