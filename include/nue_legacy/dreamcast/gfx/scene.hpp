// Between the two halves of the PowerVR2: the registers, the tile accelerator and the sync generator, which turn what a program writes into a Scene, and the renderers, which draw one. A renderer sees no register
// and no command stream; the front half draws nothing.
//
// Words named isp, tsp and texture are the chip's own (research/dreamcast.md 7.3): the front half does not unpack what only a renderer needs.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::dreamcast::gfx {

// Screen pixels (y down), 1 / w as the depth (larger is nearer), colours as 0xAARRGGBB with the offset colour beside. Intensities are multiplied with their face colour already. The second set is for polygons
// inside a modifier volume (Strip::two_volumes).
struct Vertex {
    float x = 0, y = 0, z = 0;
    float u = 0, v = 0;
    uint32_t color = 0xFFFFFFFF, offset = 0;
    float u1 = 0, v1 = 0;
    uint32_t color1 = 0xFFFFFFFF, offset1 = 0;
};

struct Strip {
    uint32_t isp = 0, tsp = 0, texture = 0;                        // `isp` with bits 25 to 22 as the control word has them: 25 textured, 24 offset colour, 23 Gouraud, 22 16-bit coordinates
    uint32_t tsp1 = 0, texture1 = 0;
    bool two_volumes = false, shadow = false;                      // takes part in modifier volumes
    uint8_t clip = 0;                                              // 0 none, 2 only inside, 3 only outside of the rectangle below, in pixels, the ends excluded
    uint16_t clip_x0 = 0, clip_y0 = 0, clip_x1 = 0, clip_y1 = 0;
    uint32_t first = 0, count = 0;                                 // vertices of the pass, a triangle strip
};
struct ModifierTriangle { float x[3], y[3], z[3]; };
struct ModifierGroup {                                             // the triangles up to one that closes a volume
    uint32_t instruction = 0;                                      // bits 31-29: 1 inside, 2 outside volume; 28-27 culling
    uint32_t first = 0, count = 0;
};

enum List : unsigned { kOpaque, kOpaqueModifier, kTranslucent, kTranslucentModifier, kPunchThrough, kListCount };

// One round of the lists. A scene has several when the program says that the chip goes over its tiles more than once.
struct Pass {
    std::vector<Vertex> vertices;
    std::vector<Strip> strips[kListCount];                         // kOpaque, kTranslucent and kPunchThrough
    std::vector<ModifierTriangle> triangles;
    std::vector<ModifierGroup> modifiers[kListCount];              // kOpaqueModifier and kTranslucentModifier
    bool presorted = false;                                        // translucent strips in the order they were sent; otherwise the chip sorts every pixel
    bool keep_depth = false;                                       // the depth of the pass before stays
};

// The registers that a renderer needs, as they were when the program started the render.
struct Scene {
    std::vector<Pass> passes;
    Strip background;                                              // three vertices of background_vertices; covers the whole screen at background_depth
    Vertex background_vertices[3];
    float background_depth = 0;
    // Where it goes: `to_texture` in the 64-bit order of video memory, else the frame buffer. `format`: FB_W_CTRL bits 2-0
    uint32_t target = 0, stride = 0;                               // bytes
    uint8_t format = 0;
    bool to_texture = false;
    uint16_t x0 = 0, y0 = 0, x1 = 639, y1 = 479;                   // of the pixel clip, both ends included
    uint32_t fb_w_ctrl = 0, scaler = 0x400;
    uint32_t fog_color_table = 0, fog_color_vertex = 0, fog_density = 0, clamp_min = 0, clamp_max = 0xFFFFFFFF;
    uint32_t shadow_scale = 0, cull = 0, punch_through_alpha = 0xFF, text_control = 0, palette_format = 0;
    const uint32_t* fog_table = nullptr;                           // 128 entries
    const uint32_t* palette = nullptr;                             // 1024 entries
    uint64_t palette_version = 0;                                  // changes with every write to it
    uint64_t hash() const;                                         // of everything, for tests without a renderer; textures by address and control word
};

// The 8 MiB of video memory in the order textures have (the "64-bit" view), and who wrote where.
class VideoMemory {
public:
    virtual ~VideoMemory() = default;
    virtual std::span<uint8_t> bytes() = 0;
    // A number that grows whenever one of these bytes is written by the program, a transfer or a renderer.
    virtual uint64_t version(uint32_t address, uint32_t bytes) const = 0;
    virtual void wrote(uint32_t address, uint32_t bytes) = 0;
    // The offset in bytes() of an address of the frame buffer view (the "32-bit" one).
    static constexpr uint32_t from_frame(uint32_t a) { return (a & 0x400000) >> 20 | (a & 0x3FFFFC) << 1 | (a & 3); }
};

// What the television shows: FB_R_*.
struct Display {
    uint32_t address = 0;                                          // frame buffer view, of the first line of the field
    uint32_t stride = 0;                                           // bytes from line to line
    uint16_t width = 0, height = 0;                                // pixels
    uint8_t format = 0;                                            // 0: 0555, 1: 565, 2: 888, 3: 0888
    bool blank = false, interlaced = false, odd = false;
    uint32_t border = 0;
};

class SceneRenderer {
public:
    virtual ~SceneRenderer() = default;
    virtual void render(const Scene& scene, VideoMemory& memory) = 0;
    // At every vertical blank. A frame buffer that the program wrote itself is read from memory.
    virtual void show(const Display& display, VideoMemory& memory) = 0;
    // The program is about to read this part of video memory: whatever was rendered there and is still only on the graphics card has to be in bytes().
    virtual void reading(uint32_t address, uint32_t bytes, VideoMemory& memory) { (void)address; (void)bytes; (void)memory; }
};

}  // namespace nue::legacy::dreamcast::gfx
