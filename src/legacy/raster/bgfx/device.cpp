#include "nue_legacy/raster/bgfx/device.hpp"

#include "device/bgfx_device.hpp"
#include "nue/core.h"

namespace nue::legacy::raster {

std::unique_ptr<Device> create_bgfx_device(const BgfxOptions& options) {
    std::string error;
    std::unique_ptr<gpu::BgfxDevice> device = gpu::BgfxDevice::start(options, error);
    if (!device) nue_log_write(NUE_LOG_ERROR, "raster", nullptr, 0, "no bgfx device: %s", error.c_str());
    return device;
}

bool resize_bgfx_device(Device& device, uint32_t width, uint32_t height) {
    auto* own = dynamic_cast<gpu::BgfxDevice*>(&device);
    if (own) own->resize(width, height);
    return own != nullptr;
}

}  // namespace nue::legacy::raster
