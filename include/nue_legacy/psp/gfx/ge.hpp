// The PSP's graphics engine between its two parts: `Ge` (gfx/ge) runs display lists, keeps the 256 registers and the matrices, reads and transforms vertices; a `GeRenderer` (gfx/render) knows pixels: textures, render
// targets in VRAM, tests, blending, the display.
#pragma once

#include "nue_legacy/psp/psp.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::psp {

// Every command leaves its 24-bit argument in the register of its number (psp.md 7.3 has the list), so this is the whole state but for the matrices.
struct GeState {
    uint32_t reg[256] = {};                                // as sceGeGetCmd returns them: command in the top byte
    float world[12] = {}, view[12] = {}, projection[16] = {}, texture[12] = {}, bone[8][12] = {};
    uint32_t arg(unsigned n) const { return reg[n] & 0xFFFFFF; }
    float real(unsigned n) const { const uint32_t bits = reg[n] << 8; float f; std::memcpy(&f, &bits, 4); return f; }
};

// A vertex after transform and lighting. Through mode: x, y in pixels, z 0 to 65535, w = 1, s and t in texels. Otherwise clip space as the projection matrix gives it, s and t scaled as the texture wants them (q for projected coordinates).
struct GeVertex { float x = 0, y = 0, z = 0, w = 1, s = 0, t = 0, q = 1, fog = 1; uint8_t color[4] = {255, 255, 255, 255}, specular[4] = {}; };
enum class GePrimitive : uint8_t { points, lines, triangles, rectangles };       // 1, 2, 3 and 2 (opposite corners) vertices each: strips, fans and patches are already taken apart

class GeRenderer {
public:
    virtual ~GeRenderer() = default;
    virtual void draw(const GeState& state, GePrimitive type, std::span<const GeVertex> vertices, bool through) = 0;      // CLEARMODE set: a clear
    virtual void load_palette(const GeState& state) = 0;                                // LOADCLUT: palettes are copied when it runs
    virtual void transfer(const GeState& state) = 0;                                    // TRANSFERSTART: a rectangle of pixels between two addresses
    virtual void textures_changed() = 0;                                               // TEXFLUSH
    virtual void finish() = 0;                                                         // the queue is empty: what the program may read now must be in memory
};

struct GeCallbacks { uint32_t signal = 0, signal_argument = 0, finish = 0, finish_argument = 0; };
class Ge {
public:
    // `base`: guest memory (psp::Memory). `signalled` and `finished`: the list's callbacks have to run (sub-interrupts of interrupt 25) with the id in the command and the address in the list.
    Ge(uint8_t* base, GeRenderer& renderer);
    ~Ge();
    GeState& state();
    int32_t enqueue(uint32_t list, uint32_t stall, int32_t callback_slot, uint32_t save_context, bool at_the_head);        // a list id, or an error
    int32_t update_stall(int32_t id, uint32_t stall);
    int32_t dequeue(int32_t id);
    void pause();
    void resume();
    enum class ListState : int32_t { completed = 0, queued = 1, drawing = 2, stalled = 3, paused = 4 };
    ListState list_state(int32_t id) const;
    ListState queue_state() const;
    bool stack(int32_t id, unsigned level, uint32_t* pc, uint32_t* offset, uint32_t* base) const;                      // sceGeGetStack
    std::function<void(int32_t slot, uint32_t id, uint32_t address)> signalled, finished;
    std::function<void(int32_t list)> completed;                                       // threads that wait for a list look again
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The display controller's side, for the renderer: which memory is on the screen.
struct DisplayFrame { uint32_t address = 0, stride = 512; uint32_t format = 3; };       // format as the GE's: 0 5650, 1 5551, 2 4444, 3 8888

}  // namespace nue::legacy::psp
