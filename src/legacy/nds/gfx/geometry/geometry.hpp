// The geometry engine: its command queue, matrices, lights, clipping, and the lists of vertices and polygons that a rasterizer draws.
#pragma once
#include "nue_legacy/nds/gfx/video.hpp"

namespace nue::legacy::nds {

class Geometry {
public:
    static std::unique_ptr<Geometry> create();
    virtual ~Geometry() = default;
    virtual void reset() = 0;
    // 0x04000060 (DISP3DCNT), 0x04000320 to 0x040006A3. Aligned, 1, 2 or 4 bytes.
    virtual void write(uint32_t address, uint32_t value, uint32_t bytes, Cycle now) = 0;
    virtual uint32_t read(uint32_t address, uint32_t bytes, Cycle now) = 0;
    virtual uint32_t take_stall() = 0;          // as VideoUnit::take_stall()
    virtual bool interrupt(Cycle now) = 0;
    virtual bool wants_dma(Cycle now) = 0;
    virtual Cycle next(Cycle now) = 0;
    virtual void vblank(Cycle now) = 0;         // a swap that was asked for happens: frame() is the new one, and commands that waited for it go on
    virtual const Frame3d& frame() const = 0;   // with the registers of the renderer as they are at line 214, when the video unit calls latch()
    virtual void latch() = 0;
};

}  // namespace nue::legacy::nds
