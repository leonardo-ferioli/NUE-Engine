// The Graphics Synthesizer between its three parts: `Gs` (gfx/gs) takes register writes and pixels and makes primitives, a `GsRenderer` draws them, and the paths that feed it (gfx/paths: GIF, VIF) and the picture
// that is shown (gfx/crtc) stand before and after. Two renderers: the exact one on the chip's own memory (gfx/gs/software), and the one through raster::Device (gfx/raster).
#pragma once

#include "nue_legacy/ps2/ps2.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::ps2 {

// Pixel storage formats, with the chip's numbers.
enum Psm : uint8_t { kCt32 = 0x00, kCt24 = 0x01, kCt16 = 0x02, kCt16S = 0x0A, kT8 = 0x13, kT4 = 0x14, kT8H = 0x1B, kT4HL = 0x24, kT4HH = 0x2C, kZ32 = 0x30, kZ24 = 0x31, kZ16 = 0x32, kZ16S = 0x3A };

// The chip's 4 MiB. Each format lies in it in its own order (pages of 8 KiB, blocks of 256 bytes, columns). Pointers count blocks (256 bytes), widths count 64 pixels.
class GsMemory {
public:
    static constexpr uint32_t kBytes = 4u << 20;
    GsMemory();
    ~GsMemory();
    uint8_t* bytes() { return bytes_; }
    uint32_t read(Psm format, uint32_t block, uint32_t width, uint32_t x, uint32_t y) const;                  // the pixel's bits, low aligned (T8H and the T4H formats: the index)
    void write(Psm format, uint32_t block, uint32_t width, uint32_t x, uint32_t y, uint32_t bits);            // other bits of the word stay
    // A rectangle as rows without padding, bytes_per_row(format, w) each: 32 bits a pixel for CT32, Z32, CT24 and Z24 (top byte 0), 16, 8, and 4 packed low nibble first.
    void read_rect(Psm format, uint32_t block, uint32_t width, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint8_t* out) const;
    void write_rect(Psm format, uint32_t block, uint32_t width, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t* in);
    // The bytes of memory that a rectangle may touch, for caches: [begin, end), whole pages.
    static void extent(Psm format, uint32_t block, uint32_t width, uint32_t w, uint32_t h, uint32_t* begin, uint32_t* end);
private:
    uint8_t* bytes_;
};
inline constexpr uint32_t bits_per_pixel(Psm f) {
    switch (f) { case kCt16: case kCt16S: case kZ16: case kZ16S: return 16; case kT8: case kT8H: return 8; case kT4: case kT4HL: case kT4HH: return 4; default: return 32; }
}
inline constexpr uint32_t bytes_per_row(Psm f, uint32_t w) { return (w * bits_per_pixel(f) + 7) / 8; }

// The registers that a primitive is drawn with, as 64-bit values of the chip (bit fields: ps2tek, "GS registers").
struct GsContextRegisters { uint64_t xyoffset = 0, tex0 = 0, tex1 = 0, clamp = 0, miptbp1 = 0, miptbp2 = 0, scissor = 0, alpha = 0, test = 0, fba = 0, frame = 0, zbuf = 0; };
struct GsState {
    uint32_t prim = 0;                                 // attribute bits of PRIM or PRMODE, whichever counts: 3 IIP, 4 TME, 5 FGE, 6 ABE, 7 AA1, 8 FST, 9 CTXT, 10 FIX
    GsContextRegisters context;                        // of the context that the primitive uses
    uint64_t texa = 0, fogcol = 0, dimx = 0, texclut = 0;
    bool dither = false, clamp_colors = true, blend_by_alpha = false;                 // DTHE, COLCLAMP, PABE
    uint8_t scan_mask = 0;
    const uint32_t* palette = nullptr;                 // 256 entries R, G, B, A in memory order, already expanded with TEXA; the entry a texel uses is palette[CSA * 16 + index]
    uint64_t palette_hash = 0;
};
struct GsVertex {
    int32_t x = 0, y = 0;                              // 12.4 fixed point, the offset taken off
    uint32_t z = 0;
    float s = 0, t = 0, q = 1;
    uint16_t u = 0, v = 0;                             // 10.4 fixed point
    uint8_t r = 0, g = 0, b = 0, a = 0, fog = 0;
};
enum class GsPrimitive : uint8_t { point, line, triangle, sprite };                   // 1, 2, 3 and 2 vertices each: strips and fans are already taken apart

// One of the two read circuits at a vertical blank.
struct GsCircuit { bool on = false; uint32_t block = 0, width = 0; Psm format = kCt32; uint32_t source_x = 0, source_y = 0, w = 0, h = 0; int32_t x = 0, y = 0; };      // x, y, w, h in picture pixels
struct GsPicture { GsCircuit circuit[2]; uint8_t alpha = 0; bool constant_alpha = false, over_background = false; uint8_t background[3] = {}; uint32_t width = 640, height = 448; FieldInfo field; bool frame_mode = false; };

class GsRenderer {
public:
    virtual ~GsRenderer() = default;
    virtual void draw(const GsState& state, GsPrimitive type, std::span<const GsVertex> vertices) = 0;       // any number of whole primitives, in order
    // GsMemory is about to be read or written outside the renderer (a transfer, a palette, the CPU): bytes [begin, end). Before a read, what was drawn there must be in memory.
    virtual void before_read(uint32_t begin, uint32_t end) = 0;
    virtual void wrote(uint32_t begin, uint32_t end) = 0;
    virtual void show(const GsPicture& picture) = 0;
};
std::unique_ptr<GsRenderer> create_software_gs_renderer(GsMemory& memory, std::function<void(uint32_t w, uint32_t h, const uint8_t* rgba)> shown);      // gfx/gs/software

// The chip as its users see it.
class Gs {
public:
    Gs(GsMemory& memory, GsRenderer& renderer);
    ~Gs();
    void write(unsigned reg, uint64_t value);                                          // a general register: PRIM 0x00 ... LABEL 0x62
    void image(std::span<const Quad> quads);                                           // pixels of a transfer from the EE (HWREG, IMAGE packets)
    uint32_t read_image(std::span<Quad> quads);                                        // pixels of a transfer to the EE
    void q_reset();                                                                   // every GIF tag sets Q to 1
    uint64_t read_privileged(uint32_t offset) const;                                   // 0x12000000 + offset: CSR 0x1000, SIGLBLID 0x1080
    void write_privileged(uint32_t offset, uint64_t value);
    void vertical_blank(const FieldInfo& field);                                       // composes the picture and shows it; CSR's VSINT and FIELD
    void horizontal_blank();
    void flush();                                                                      // gives the renderer the primitives that are still collected
    std::function<void()> interrupt;                                                    // an event in CSR that IMR lets through: raise kIntcGs
    void reset();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::ps2
