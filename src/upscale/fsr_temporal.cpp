// FSR2 and FSR3: AMD's temporal upscalers, registered with an honest per-device probe; neither can run yet.
//
// FSR 2 (2.2, https://github.com/GPUOpen-Effects/FidelityFX-FSR2): MIT-form licence, source and shaders may be ported with the notice. It ships D3D12 and Vulkan
// backends and documents a CUSTOM backend interface (FfxFsr2Interface: create resources and pipelines, schedule compute jobs, execute them). Plan: implement
// that interface on bgfx compute inside this module, which needs no native hook and would also reach Metal (iOS) and Vulkan (Android). Not started; the
// passes are HLSL compute (CS 6.2) and need typed UAV loads of RGBA16 (AMD's stated requirement), to be checked per renderer.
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

constexpr uint32_t kFsr2Renderers = (1u << NUE_RENDERER_D3D11) | (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN) | (1u << NUE_RENDERER_METAL);
constexpr uint32_t kFsr3Renderers = (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN);

void fsr2_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps | NUE_UPSCALE_CAP_SHARPEN;
    info->renderers = kFsr2Renderers;   // the targets of the planned bgfx compute port
    info->max_framegen = NUE_FRAMEGEN_OFF;
    info->available = NUE_FALSE;
    std::snprintf(info->version, sizeof(info->version), "2.2 (planned)");
    const DeviceFacts f = device_facts(gfx);
    if (reason_wrong_renderer(f, kFsr2Renderers, "D3D11/12, Vulkan or Metal", info)) return;
    if (f.live && !f.compute) {
        std::snprintf(info->reason, sizeof(info->reason), "needs compute shaders (%s has none here)", nue_renderer_name(f.renderer));
        return;
    }
    std::snprintf(info->reason, sizeof(info->reason), "planned (FSR 2.2 on bgfx compute); the game must give depth, motion and jitter");
}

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

extern const nue_upscaler_ops kFsr2, kFsr3;
const nue_upscaler_ops kFsr2 = {sizeof(nue_upscaler_ops), NUE_UPSCALER_FSR2, "FSR 2", fsr2_probe, temporal_refuse_create, nullptr, nullptr, temporal_refuse_dispatch, nullptr, nullptr};
const nue_upscaler_ops kFsr3 = {sizeof(nue_upscaler_ops), NUE_UPSCALER_FSR3, "FSR 3", fsr3_probe, temporal_refuse_create, nullptr, nullptr, temporal_refuse_dispatch, nullptr, nullptr};

}  // namespace nueup
