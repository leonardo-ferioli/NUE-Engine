#include "nue_legacy/raster/bgfx/device.hpp"

#include "nue/core.h"

#include <bgfx/bgfx.h>

namespace nue::legacy::raster {

// Not written yet. The file is here so that the module has something to build against bgfx.
std::unique_ptr<Device> create_bgfx_device(const BgfxOptions&) {
    nue_log_write(NUE_LOG_ERROR, "raster", nullptr, 0, "the bgfx device is not written yet (bgfx API %u)", unsigned(BGFX_API_VERSION));
    return nullptr;
}

}  // namespace nue::legacy::raster
