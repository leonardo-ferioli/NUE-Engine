// The Nintendo 64's rasteriser between its three parts. `Rdp` (gfx/rdp) keeps its state: modes, combiner, colours, tiles, the 4 KiB of texture memory, the images; it takes the RDP's own commands, from display lists and from the
// signal processor alike. The display list interpreters (gfx/lists) stand before it: they do what the graphics microcode does and hand it triangles. An `RdpRenderer` (gfx/render) draws.
#pragma once

#include "nue_legacy/n64/n64.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::n64 {

enum class TexelFormat : uint8_t { rgba = 0, yuv = 1, ci = 2, ia = 3, i = 4 };
struct Tile {
    TexelFormat format = TexelFormat::rgba;
    uint8_t size = 0;                                      // 0 4 bits, 1 8, 2 16, 3 32
    uint16_t line = 0, tmem = 0;                           // in words of 64 bits
    uint8_t palette = 0;
    bool clamp_s = false, mirror_s = false, clamp_t = false, mirror_t = false;
    uint8_t mask_s = 0, mask_t = 0, shift_s = 0, shift_t = 0;
    uint16_t left = 0, top = 0, right = 0, bottom = 0;     // 10.2 fixed point
};
struct ImageRegister { TexelFormat format = TexelFormat::rgba; uint8_t size = 2; uint16_t width = 0; uint32_t address = 0; };     // address: physical

struct RdpState {
    uint64_t other_modes = 0;                              // the 56 bits of "set other modes": n64.md 7.3 has every field
    uint64_t combine = 0;                                  // the 56 bits of "set combine mode"
    uint8_t primitive[4] = {}, environment[4] = {}, fog[4] = {}, blend[4] = {};
    uint8_t primitive_lod_fraction = 0, primitive_lod_min = 0;
    uint16_t primitive_depth = 0, primitive_depth_delta = 0;
    uint32_t fill = 0;
    uint64_t convert = 0;                                  // YUV constants
    uint8_t key_center[3] = {}, key_scale[3] = {};
    uint16_t key_width[3] = {};
    uint16_t scissor[4] = {};                              // left, top, right, bottom, 10.2
    uint8_t scissor_field = 0;
    Tile tile[8];
    ImageRegister color_image, depth_image, texture_image;
    alignas(16) uint8_t tmem[4096] = {};                   // big-endian, as the chip has it; the words of odd rows are NOT swapped here
    unsigned cycle_type() const { return unsigned(other_modes >> 52 & 3); }                      // 0 one cycle, 1 two, 2 copy, 3 fill
};

// A vertex of a triangle: clip space from a display list, or screen space with w = 1 from the RDP's own triangle commands. Texture coordinates in texels of the tile's space before shift and mask.
struct RdpVertex { float x = 0, y = 0, z = 0, w = 1, s = 0, t = 0; uint8_t color[4] = {255, 255, 255, 255}; };
struct Viewport { float scale[3] = {160, 120, 511}, translate[3] = {160, 120, 511}; };          // pixels of the colour image; depth 0 to 1023
struct TriangleState { uint8_t tile = 0, levels = 0; bool textured = false, shaded = true, depth = false, cull_front = false, cull_back = false; Viewport viewport; };
struct RectangleCommand { uint16_t left = 0, top = 0, right = 0, bottom = 0; uint8_t tile = 0; int16_t s = 0, t = 0; int16_t dsdx = 0, dtdy = 0; bool flip = false, textured = false; };      // 10.2, 10.5, 5.10

class RdpRenderer {
public:
    virtual ~RdpRenderer() = default;
    virtual void triangles(const RdpState& state, const TriangleState& how, std::span<const RdpVertex> vertices) = 0;     // three each
    virtual void rectangle(const RdpState& state, const RectangleCommand& rectangle) = 0;                                    // fill, texture, copy: by the cycle type
    virtual void image_changed(const RdpState& state) = 0;                              // a new colour or depth image
    // RDRAM is about to be read by a texture load, or was written by the CPU: what was drawn there must be in memory, or is no longer true.
    virtual void before_read(uint32_t physical, uint32_t bytes) = 0;
    virtual void wrote(uint32_t physical, uint32_t bytes) = 0;
    virtual void sync_full(const RdpState& state) = 0;                                  // the frame's commands are over
};

class Rdp {
public:
    // `memory`: RDRAM, big-endian bytes.
    Rdp(std::span<uint8_t> memory, RdpRenderer& renderer);
    ~Rdp();
    const RdpState& state() const { return state_; }
    RdpRenderer& renderer() { return renderer_; }
    // One command of the RDP by its opcode without the two top bits (0x08 to 0x3F). `words`: all of its 32-bit words, already in host order: 2, 4 for a texture rectangle, up to 44 for a triangle.
    void command(unsigned opcode, std::span<const uint32_t> words);
    static unsigned words_of(unsigned opcode);                                          // how many
    // A run of commands as the signal processor writes it, [begin, end) in memory (or in DMEM, given as `from`).
    void run(std::span<const uint8_t> from, uint32_t begin, uint32_t end);
    std::function<void()> full_sync;                                                     // "sync full" ran: the DP interrupt
private:
    std::span<uint8_t> memory_;
    RdpRenderer& renderer_;
    RdpState state_;
};

// Texels of a tile as rgba8, from texture memory: what a texture is before wrapping. `width` and `height` in texels.
struct TileTexels { uint32_t width = 0, height = 0; std::vector<uint8_t> rgba; };
TileTexels decode_tile(const RdpState& state, unsigned tile);

}  // namespace nue::legacy::n64
