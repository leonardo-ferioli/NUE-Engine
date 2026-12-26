// The graphics processor as the machine sees it: the pipe, the registers of the command processor (0x0C000000) and of the pixel engine (0x0C001000), and pictures that
// go out. Everything below them draws through the Gpu interface of Direct3D 11.X (Level B): NullGpu in tests, NUE's bgfx for output.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/dol/gfx/stream.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::dol::gx {

struct ProcessorDesc {
    Machine machine;
    d3d11x::Gpu* gpu = nullptr;                                     // null: the stream is read, its interrupts are raised, nothing is drawn
    uint32_t scale = 1;                                             // times the console's 640 x 528
    // The FIFO of the processor side, which PI keeps (dol/system ProcessorInterface): where bytes go while the pipe is not linked to this processor.
    std::function<uint32_t()> fifo_base, fifo_end, fifo_write;
    std::function<void(uint32_t)> set_fifo_write;
    // The game copied its frame to memory: `image` holds it. The console's video interface shows it when it scans that address.
    std::function<void(uint32_t address, d3d11x::ResourceId image, uint32_t width, uint32_t height)> copied;
};

class Processor : public PipeTarget {
public:
    static std::unique_ptr<Processor> create(const ProcessorDesc& desc);
    static constexpr uint32_t kCommandBase = 0x0C000000, kCommandBytes = 0x100, kPixelBase = 0x0C001000, kPixelBytes = 0x100;
    virtual Device& command() = 0;
    virtual Device& pixel_engine() = 0;
    virtual void present(uint32_t address) = 0;                     // the picture that was copied there, or the YUYV that the processor wrote there
    // The window at 0x08000000: one pixel of the embedded frame buffer.
    virtual uint32_t peek(uint32_t x, uint32_t y, bool depth) = 0;
    virtual void poke(uint32_t x, uint32_t y, bool depth, uint32_t value) = 0;
    virtual const State& state() const = 0;
    virtual void flush() = 0;                                       // draws what is waiting
};

}  // namespace nue::legacy::dol::gx
