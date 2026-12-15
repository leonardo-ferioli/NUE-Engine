// XESS and DLSS: the temporal vendor upscalers, registered so that nue_upscale_list says honestly what this machine has and what is still missing.
//
// Nothing of the vendors is in this repository or linked into libnue: no header, no library, no binary (docs/UPSCALING.md section 3). The probe only looks
// at the renderer in use, the GPU vendor and whether the vendor runtime sits next to the executable (the directory a game ships it in). It does not load it:
//   * XeSS (Intel): libxess.dll; the headers say MIT, the redistribution terms of the DLL were not verified.
//   * DLSS (NVIDIA): through Streamline (sl.interposer.dll + the feature DLLs) or NGX (nvngx_dlss.dll). The NVIDIA RTX SDK licence restricts the SDK to
//     systems with NVIDIA GPUs and forbids putting it under an open-source licence: a plugin module built from it cannot live in this public MIT repository.
//
// What blocks a real dispatch (both): the vendor call records into the NATIVE command list of D3D12 / Vulkan (or the D3D11 context) with NATIVE resources,
// and bgfx exposes neither. That access point is the graphics module's (docs/UPSCALING.md plan step 3). Streamline has a second requirement: slInit must run
// before the D3D / Vulkan device is created, i.e. inside nue_gfx_create. Until both exist these providers report available = false with the reason (at most
// 95 characters: nue_upscaler_info.reason), create() refuses and AUTO skips them.
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "probe_util.h"

namespace nueup {

// Shared with fsr_temporal.cpp.
extern const uint32_t kTemporalCaps;
const uint32_t kTemporalCaps = NUE_UPSCALE_CAP_TEMPORAL | NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER |
                               NUE_UPSCALE_CAP_HDR | NUE_UPSCALE_CAP_REACTIVE_MASK;
nue_result temporal_refuse_create(nue_gfx, const nue_upscale_desc* desc, int32_t, int32_t, void**) {
    return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s' is registered but not integrated yet (src/upscale/README.md)", nue_upscaler_name(desc->upscaler));
}
nue_result temporal_refuse_dispatch(void*, const nue_upscale_inputs*) { return NUE_ERR_UNSUPPORTED; }

namespace {

constexpr uint32_t kNativeApis = (1u << NUE_RENDERER_D3D11) | (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN);

void xess_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps | NUE_UPSCALE_CAP_ML;
    info->renderers = kNativeApis;   // D3D11: Intel GPUs only (xess_d3d11.h)
    info->max_framegen = NUE_FRAMEGEN_OFF;   // XeSS frame generation is a separate SDK, not wired
    info->available = NUE_FALSE;
    const DeviceFacts f = device_facts(gfx);
#if defined(_WIN32)
    if (reason_wrong_renderer(f, kNativeApis, "D3D12, Vulkan or D3D11", info)) return;
    if (f.live && f.renderer == NUE_RENDERER_D3D11 && f.vendor != kPciIntel) {
        std::snprintf(info->reason, sizeof(info->reason), "XeSS on D3D11 needs an Intel GPU: use D3D12 or Vulkan");
        return;
    }
    if (!runtime_next_to_exe("libxess.dll")) {
        std::snprintf(info->reason, sizeof(info->reason), "libxess.dll not installed next to the game");
        return;
    }
    std::snprintf(info->reason, sizeof(info->reason), "libxess.dll found; waits for the gfx native D3D12/Vulkan hook");
#else
    (void)f;
    std::snprintf(info->reason, sizeof(info->reason), "XeSS is wired for Windows only");
#endif
}

void dlss_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps | NUE_UPSCALE_CAP_ML;
    info->renderers = kNativeApis;
    info->max_framegen = NUE_FRAMEGEN_OFF;   // DLSS frame generation (Streamline DLSS-G) is not wired
    info->available = NUE_FALSE;
    const DeviceFacts f = device_facts(gfx);
#if defined(_WIN32)
    if (f.vendor != 0 && f.vendor != kPciNvidia) {
        std::snprintf(info->reason, sizeof(info->reason), "needs an NVIDIA RTX GPU (this GPU: PCI vendor 0x%04X)", unsigned(f.vendor));
        return;
    }
    if (reason_wrong_renderer(f, kNativeApis, "D3D12, Vulkan or D3D11", info)) return;
    const bool streamline = runtime_next_to_exe("sl.interposer.dll");
    const bool ngx = runtime_next_to_exe("nvngx_dlss.dll");
    if (!streamline && !ngx) {
        std::snprintf(info->reason, sizeof(info->reason), "DLSS runtime (Streamline or nvngx_dlss.dll) not installed next to the game");
        return;
    }
    std::snprintf(info->reason, sizeof(info->reason), "%s found; waits for the gfx native D3D12/Vulkan hook", streamline ? "Streamline" : "nvngx_dlss.dll");
#else
    (void)f;
    std::snprintf(info->reason, sizeof(info->reason), "DLSS is Windows only (Streamline / NGX)");
#endif
}

}  // namespace

extern const nue_upscaler_ops kXess, kDlss;
const nue_upscaler_ops kXess = {sizeof(nue_upscaler_ops), NUE_UPSCALER_XESS, "XeSS", xess_probe, temporal_refuse_create, nullptr, nullptr, temporal_refuse_dispatch, nullptr, nullptr};
const nue_upscaler_ops kDlss = {sizeof(nue_upscaler_ops), NUE_UPSCALER_DLSS, "DLSS", dlss_probe, temporal_refuse_create, nullptr, nullptr, temporal_refuse_dispatch, nullptr, nullptr};

}  // namespace nueup
