// XESS and DLSS: the temporal vendor upscalers, registered so that nue_upscale_list says honestly what this machine has and what is still missing.
//
// Nothing of the vendors is in this repository or linked into libnue: no header, no library, no binary (docs/UPSCALING.md section 3). The probe only looks
// for the vendor runtime next to the executable (the directory a game ships it in) and at the GPU vendor. It does not load the runtime:
//   * XeSS (Intel): libxess.dll; the headers say MIT, the redistribution terms of the DLL were not verified.
//   * DLSS (NVIDIA): through Streamline (sl.interposer.dll + the feature DLLs) or NGX (nvngx_dlss.dll). The NVIDIA RTX SDK licence restricts the SDK to
//     systems with NVIDIA GPUs and forbids putting it under an open-source licence: a plugin module built from it cannot live in this public MIT repository.
//
// What blocks a real dispatch (both): the vendor call records into the NATIVE command list of D3D12 / Vulkan (or the D3D11 context) with NATIVE resources,
// and bgfx exposes neither. That access point is the graphics module's (requested from the gfx session, docs/UPSCALING.md plan step 3). Streamline has a
// second requirement: slInit must run before the D3D / Vulkan device is created, i.e. inside nue_gfx_create. Until both exist these providers report
// available = false with the reason, create() refuses and AUTO skips them.
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"

#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace nueup {
namespace {

constexpr uint32_t kTemporalCaps = NUE_UPSCALE_CAP_TEMPORAL | NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER |
                                   NUE_UPSCALE_CAP_HDR | NUE_UPSCALE_CAP_REACTIVE_MASK | NUE_UPSCALE_CAP_ML;
constexpr uint32_t kPciNvidia = 0x10DE, kPciIntel = 0x8086;
const char kNeedsHook[] = "needs the gfx native command hook (D3D12/Vulkan), not available yet";

// True when `name` exists in the directory of the running executable. [any]
bool runtime_next_to_exe(const char* name) {
#if defined(_WIN32)
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return false;
    size_t at = size_t(slash - path) + 1;
    for (const char* c = name; *c && at + 1 < MAX_PATH; ++c) path[at++] = wchar_t(*c);
    path[at] = 0;
    const DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    (void)name;
    return false;
#endif
}

// PCI vendor of the adapter the gfx context uses, 0 when unknown (no live renderer).
uint32_t gpu_vendor(nue_gfx gfx) {
    if (!gfx) return 0;
    nue_gfx_native n;
    std::memset(&n, 0, sizeof(n));
    n.struct_size = sizeof(n);
    if (NUE_FAILED(nue_gfx_get_native(gfx, &n)) || !n.bgfx_initialized || n.renderer == NUE_RENDERER_NOOP) return 0;
    nue_gfx_caps caps;
    std::memset(&caps, 0, sizeof(caps));
    caps.struct_size = sizeof(caps);
    if (NUE_FAILED(nue_gfx_get_caps(gfx, &caps))) return 0;
    return caps.vendor_id;
}

void xess_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps;
    info->renderers = (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN) | (1u << NUE_RENDERER_D3D11);   // D3D11: Intel GPUs only (xess_d3d11.h)
    info->max_framegen = NUE_FRAMEGEN_OFF;   // XeSS frame generation is a separate SDK, not wired
    info->available = NUE_FALSE;
#if defined(_WIN32)
    if (!runtime_next_to_exe("libxess.dll")) {
        std::snprintf(info->reason, sizeof(info->reason), "libxess.dll not installed next to the game; %s", kNeedsHook);
        return;
    }
    const uint32_t vendor = gpu_vendor(gfx);
    std::snprintf(info->reason, sizeof(info->reason), "libxess.dll found (%s GPU); %s", vendor == kPciIntel ? "Intel XMX" : "DP4a path, SM 6.4", kNeedsHook);
#else
    (void)gfx;
    std::snprintf(info->reason, sizeof(info->reason), "XeSS runtime is Windows only here; %s", kNeedsHook);
#endif
}

void dlss_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps;
    info->renderers = (1u << NUE_RENDERER_D3D11) | (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN);
    info->max_framegen = NUE_FRAMEGEN_OFF;   // DLSS frame generation (Streamline DLSS-G) is not wired
    info->available = NUE_FALSE;
#if defined(_WIN32)
    const uint32_t vendor = gpu_vendor(gfx);
    if (vendor != 0 && vendor != kPciNvidia) {
        std::snprintf(info->reason, sizeof(info->reason), "needs an NVIDIA RTX GPU (this adapter: PCI vendor 0x%04X)", unsigned(vendor));
        return;
    }
    const bool streamline = runtime_next_to_exe("sl.interposer.dll");
    const bool ngx = runtime_next_to_exe("nvngx_dlss.dll");
    if (!streamline && !ngx) {
        std::snprintf(info->reason, sizeof(info->reason), "DLSS runtime (Streamline or nvngx_dlss.dll) not installed next to the game");
        return;
    }
    std::snprintf(info->reason, sizeof(info->reason), "%s found; %s", streamline ? "Streamline" : "nvngx_dlss.dll", kNeedsHook);
#else
    (void)gfx;
    std::snprintf(info->reason, sizeof(info->reason), "DLSS is Windows only here (Streamline / NGX)");
#endif
}

nue_result refuse_create(nue_gfx, const nue_upscale_desc* desc, int32_t, int32_t, void**) {
    return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s' is registered but not integrated yet (docs/UPSCALING.md)", nue_upscaler_name(desc->upscaler));
}
nue_result refuse_dispatch(void*, const nue_upscale_inputs*) { return NUE_ERR_UNSUPPORTED; }

}  // namespace

extern const nue_upscaler_ops kXess, kDlss;
const nue_upscaler_ops kXess = {sizeof(nue_upscaler_ops), NUE_UPSCALER_XESS, "XeSS", xess_probe, refuse_create, nullptr, nullptr, refuse_dispatch, nullptr, nullptr};
const nue_upscaler_ops kDlss = {sizeof(nue_upscaler_ops), NUE_UPSCALER_DLSS, "DLSS", dlss_probe, refuse_create, nullptr, nullptr, refuse_dispatch, nullptr, nullptr};

}  // namespace nueup
