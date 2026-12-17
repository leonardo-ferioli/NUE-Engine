// FSR3: AMD's temporal upscaler with frame generation, registered with an honest per-device probe; it cannot run yet. FSR 2 is real: fsr2/fsr2.cpp.
//
// FSR 2 runs on bgfx compute with AMD's own shaders (fsr2/), it needs no native hook.
//
// FSR 3 (AMD FidelityFX SDK, upscaler 3.1.x + frame generation): the SDK's licence (docs/license.md of the SDK) allows redistribution in binary form only
// and forbids reverse engineering, so none of it can be ported into this MIT repository: FSR 3 would be the SDK's runtime loaded at run time, with its D3D12 /
// Vulkan backends only, through the gfx native hook; frame generation also replaces the swap chain (a proxy IDXGISwapChain4 / replaced VkSwapchainKHR), which
// is gfx-side work too.
//
// Both need from the game, every frame: depth, motion vectors and a jittered projection (docs/UPSCALING.md section 2). The legacy D3D9 layer can derive
// camera motion from depth and matrices but not the motion of moving objects: without it they ghost.
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "probe_util.h"

namespace nueup {

extern const uint32_t kTemporalCaps;   // vendor_runtime.cpp
nue_result temporal_refuse_create(nue_gfx, const nue_upscale_desc*, int32_t, int32_t, void**);
nue_result temporal_refuse_dispatch(void*, const nue_upscale_inputs*);

namespace {

constexpr uint32_t kFsr3Renderers = (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN);

void fsr3_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps | NUE_UPSCALE_CAP_SHARPEN | NUE_UPSCALE_CAP_FRAME_GEN;
    info->renderers = kFsr3Renderers;
    info->max_framegen = NUE_FRAMEGEN_X2;   // what FSR 3 frame generation offers once integrated
    info->available = NUE_FALSE;
    const DeviceFacts f = device_facts(gfx);
    if (reason_wrong_renderer(f, kFsr3Renderers, "D3D12 or Vulkan", info)) return;
#if defined(_WIN32)
    std::snprintf(info->reason, sizeof(info->reason), "needs the AMD FidelityFX SDK runtime and the gfx native D3D12/Vulkan hook");
#else
    std::snprintf(info->reason, sizeof(info->reason), "needs the FidelityFX SDK runtime (Windows D3D12/Vulkan builds only)");
#endif
}

}  // namespace

extern const nue_upscaler_ops kFsr3;
const nue_upscaler_ops kFsr3 = {sizeof(nue_upscaler_ops), NUE_UPSCALER_FSR3, "FSR 3", fsr3_probe, temporal_refuse_create, nullptr, nullptr, temporal_refuse_dispatch, nullptr, nullptr};

}  // namespace nueup
