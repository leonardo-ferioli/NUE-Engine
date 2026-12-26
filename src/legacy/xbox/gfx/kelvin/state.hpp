// What the 3D class remembers: the last parameter of every method, and what lies behind the methods that load an array. This is the whole input of the shader
// generators, the texture cache and the draws: they read it and keep nothing of their own that depends on the order of the methods.
#pragma once
#include "kelvin/methods.hpp"

#include <array>
#include <cstring>
#include <vector>

namespace nue::legacy::xbox::gfx {

struct KelvinState {
    std::array<uint32_t, kMethodEnd / 4> registers{};
    std::array<std::array<uint32_t, 4>, 136> program{};             // vertex program, by slot
    std::array<std::array<float, 4>, 192> constants{};
    std::array<std::array<float, 4>, 16> attribute{};               // values of attributes without an array
    // Memory objects bound by the kDma methods, already resolved: physical base address and limit.
    struct Dma { uint32_t base = 0, limit = 0; };
    Dma texture_a, texture_b, state, color, zeta, vertex_a, vertex_b, semaphore, report, notify;
    // Grows when something the name says changes, so that whoever derives from it can keep the result.
    uint32_t program_version = 0, constants_version = 0;

    uint32_t get(uint32_t method) const { return registers[method / 4]; }
    float getf(uint32_t method) const { float f; std::memcpy(&f, &registers[method / 4], 4); return f; }
    bool on(uint32_t method) const { return registers[method / 4] != 0; }
    uint32_t bits(uint32_t method, unsigned first, unsigned count) const { return registers[method / 4] >> first & ((1u << count) - 1); }
    uint32_t texture(unsigned stage, uint32_t method) const { return registers[(method + 0x40 * stage) / 4]; }
    bool uses_program() const { return (get(kVertexMode) & 3) == 2; }
};

enum class Primitive : uint32_t { Points = 1, Lines, LineLoop, LineStrip, Triangles, TriangleStrip, TriangleFan, Quads, QuadStrip, Polygon };

// Everything between kBeginEnd with a primitive and kBeginEnd with 0. One of the three has something: ranges of the arrays, indices into them, or vertices in the stream.
struct Batch {
    Primitive primitive = Primitive::Triangles;
    struct Range { uint32_t first, count; };
    std::vector<Range> ranges;                                      // kDrawArrays; neighbours are joined
    std::vector<uint32_t> indices;                                  // kElements16, kElement32
    std::vector<uint32_t> inline_words;                             // kInlineArray: vertices in the layout of the enabled arrays, one after the other
    std::vector<std::array<std::array<float, 4>, 16>> vertices;     // given by hand: complete when the position was written
};

// The 2D classes, resolved: a rectangle from memory to memory.
struct Blit { uint32_t source, source_pitch, destination, destination_pitch, format, x, y, to_x, to_y, width, height, operation; };        // format: of class 0x62; operation 3 copies

// What the front end asks of the drawing side. draw/renderer.cpp implements it over nue::d3d11x::Gpu; tests of the front end give one that writes down the calls.
class Renderer {
public:
    virtual ~Renderer() = default;
    virtual void clear(const KelvinState& state, uint32_t what) = 0;                            // the parameter of kClear
    virtual void draw(const KelvinState& state, const Batch& batch) = 0;
    virtual void blit(const Blit& blit) = 0;
    virtual void reset_pixel_count() = 0;
    virtual void report(uint32_t physical) = 0;                                                 // writes the 16 bytes of a report there, when the count is known
    // Everything drawn so far reaches the memory that the game looks at: before a fence is signaled.
    virtual void finish() = 0;
    virtual void present(const struct Picture& picture) = 0;
};

// What the display shows: the buffer at PCRTC's start address in the mode the kernel set, and the overlay over it.
struct Picture {
    uint32_t address = 0, pitch = 0, width = 0, height = 0;
    uint32_t format = 0x12;                                         // texture format number of the linear layout: 0x10 1555, 0x11 565, 0x12 8888, 0x1C x555, 0x1E x888
    struct Overlay {
        bool on = false, color_key = false, uyvy = false;
        uint32_t address = 0, pitch = 0, key = 0;
        float from_x = 0, from_y = 0, step_x = 1, step_y = 1;       // source pixels, and per output pixel
        int32_t x = 0, y = 0, width = 0, height = 0;                // on the picture
    } overlay;
};

}  // namespace nue::legacy::xbox::gfx
