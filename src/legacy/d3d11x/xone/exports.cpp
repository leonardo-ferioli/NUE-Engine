#include "xone/exports.hpp"
#include "nue_legacy/xone/library.hpp"
#include "xone/context.hpp"
#include "xone/device.hpp"
#include "xone/dxgi.hpp"
#include "xone/session.hpp"
#include "xone/xg.hpp"

namespace nue::d3d11x::xone {

static HResult D3D11XCreateDeviceX(const void*, void** device, void** context) {
    Session& s = live();
    if (device) *device = s.device_object->share();
    if (context) *context = s.immediate->share();
    return abi::S_Ok;
}
// 32 MB of fast memory, mapped by the title at addresses it reserved. Those addresses are ordinary memory here, and nothing has to move.
static HResult D3DMapEsramMemory(uint32_t, void*, uint32_t, const uint32_t*) { return abi::S_Ok; }

void add_exports() {
    static constexpr abi::Export kDevice[] = {
        NUE_XONE_EXPORT("d3d11_x.dll", D3D11XCreateDeviceX),
        NUE_XONE_ACCEPTED("d3d11_x.dll", D3DMapEsramMemory, "the memory it was reserved as is used"),
        NUE_XONE_EXPORT("d3d11_x.dll", DXGIXPresentArray),
    };
    static constexpr abi::Export kLayout[] = {
        NUE_XONE_EXPORT("xg_x.dll", XGCreateTexture1DComputer),
        NUE_XONE_EXPORT("xg_x.dll", XGCreateTexture2DComputer),
        NUE_XONE_EXPORT("xg_x.dll", XGCreateTexture3DComputer),
        NUE_XONE_EXPORT("xg_x.dll", XGComputeOptimalTileMode),
        NUE_XONE_EXPORT("xg_x.dll", XGComputeOptimalDepthStencilTileModes),
        NUE_XONE_EXPORT("xg_x.dll", XGComputeTexture2DLayout),
        NUE_XONE_EXPORT("xg_x.dll", XGComputeTexture3DLayout),
    };
    static const bool once = [] {
        abi::add_library("d3d11_x.dll", kDevice, std::size(kDevice));
        abi::add_library("xg_x.dll", kLayout, std::size(kLayout));
        return true;
    }();
    (void)once;
}

}  // namespace nue::d3d11x::xone
