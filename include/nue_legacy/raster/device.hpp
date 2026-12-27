// The renderer that a console's graphics layer draws through. Small on purpose: textures, one kind of vertex, pixel programs, passes, copies, reading back, showing. A new output implements this and
// nothing else. One thread uses a device.
//
// Draws take effect in the order they are given, one after the other, also where they overlap: these chips have no other order. Data passed as a span is read before the call returns.
#pragma once

#include "nue_legacy/raster/program.hpp"

#include <span>

namespace nue::legacy::raster {

struct Caps {
    const char* name = "";
    uint32_t max_texture_size = 4096;
    bool read_target = false;              // Source::target works. Without it the layer copies the target to a texture first
};

struct TextureDesc {
    uint32_t width = 0, height = 0, levels = 1;
    Format format = Format::rgba8;
    bool target = false;                   // may be drawn to (Format::depth always is)
};

struct Sampler {
    Filter min = Filter::point, mag = Filter::point, mip = Filter::point;
    bool mips = false;                     // false: only level 0
    Wrap u = Wrap::repeat, v = Wrap::repeat;
    friend bool operator==(const Sampler&, const Sampler&) = default;
};

struct Blend {
    bool enable = false;
    BlendFactor src = BlendFactor::one, dst = BlendFactor::zero, src_alpha = BlendFactor::one, dst_alpha = BlendFactor::zero;
    BlendOp op = BlendOp::add, op_alpha = BlendOp::add;
    uint8_t write_mask = 0xF;              // bit 0 red .. bit 3 alpha
    Float4 constant;
    friend bool operator==(const Blend&, const Blend&) = default;
};

struct Depth {
    bool test = false, write = false;
    Compare compare = Compare::less_equal;
    float bias = 0;                        // added to the depth, in units of the whole range (0 to 1)
    bool stencil = false;
    Compare stencil_compare = Compare::always;
    StencilOp stencil_fail = StencilOp::keep, stencil_depth_fail = StencilOp::keep, stencil_pass = StencilOp::keep;
    uint8_t stencil_reference = 0, stencil_read_mask = 0xFF, stencil_write_mask = 0xFF;
    friend bool operator==(const Depth&, const Depth&) = default;
};

enum class Load : uint8_t { keep, clear, discard };        // what a pass finds in its attachments

struct PassDesc {
    Texture color, depth;                  // depth may be none. Same size
    Load color_load = Load::keep, depth_load = Load::keep, stencil_load = Load::keep;
    Float4 clear_color;
    float clear_depth = 1.0f;
    uint8_t clear_stencil = 0;
};

struct DrawDesc {
    Program program;
    Topology topology = Topology::triangles;
    std::span<const Vertex> vertices;
    std::span<const uint32_t> indices;     // empty: the vertices in order
    Texture textures[PixelProgram::kMaxSamplers];
    Sampler samplers[PixelProgram::kMaxSamplers];
    std::span<const Float4> constants;
    Blend blend;
    Depth depth;
    Cull cull = Cull::none;
    Rect viewport;                         // pixels of the target, y from the top; empty: all of it
    Rect scissor;                          // empty: the viewport
};

struct PresentDesc {
    Rect source;                           // of the texture; empty: all of it
    float aspect = 0;                      // width / height of the picture on a screen; 0: of the source
    Filter filter = Filter::linear;
};

class Device {
public:
    virtual ~Device() = default;
    virtual const Caps& caps() const = 0;

    virtual Texture create_texture(const TextureDesc& desc) = 0;                 // {} when it cannot be made; its contents are not defined until something writes them
    // `pixels`: rows of `pitch` bytes. The rectangle lies inside the level; empty: all of it.
    virtual void update_texture(Texture texture, uint32_t level, Rect area, const void* pixels, uint32_t pitch) = 0;
    virtual Program create_program(const PixelProgram& program) = 0;             // {} with a line in the log when check() finds something
    virtual void destroy(Texture texture) = 0;
    virtual void destroy(Program program) = 0;

    virtual void begin_pass(const PassDesc& pass) = 0;
    virtual void draw(const DrawDesc& draw) = 0;                                 // between begin_pass and end_pass
    virtual void end_pass() = 0;

    // Outside a pass. Copies a rectangle, stretched when the sizes differ.
    virtual void copy(Texture to, Rect to_area, Texture from, Rect from_area, Filter filter) = 0;
    // Outside a pass. Rows of `pitch` bytes, in the texture's format; waits for the graphics card. False when the device keeps no pixels.
    virtual bool read_back(Texture texture, Rect area, void* pixels, uint32_t pitch) = 0;

    // Shows a texture and ends the frame.
    virtual void present(Texture texture, const PresentDesc& desc) = 0;
};

}  // namespace nue::legacy::raster
