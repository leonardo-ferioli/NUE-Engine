// GX on this console: puts the graphics processor of dol/gfx on the guest's bus and pipe. What it needs of the system arrives as functions, so that neither module
// builds the other: a port gives the ProcessorInterface's FIFO and calls present() from the VideoInterface's on_field.
#pragma once
#include "nue_legacy/dol/bridge/guest.hpp"
#include "nue_legacy/dol/gfx/processor.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::gamecube {

struct GfxDesc {
    d3d11x::Gpu* gpu = nullptr;
    uint32_t scale = 1;
    std::function<uint32_t()> fifo_base, fifo_end, fifo_write;
    std::function<void(uint32_t)> set_fifo_write;
};
std::unique_ptr<dol::gx::Processor> attach_gfx(dol::Guest& guest, const GfxDesc& desc);      // detached when it goes

}  // namespace nue::legacy::gamecube
