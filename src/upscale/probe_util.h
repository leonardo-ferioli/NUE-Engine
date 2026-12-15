// Small helpers for provider probes (src/upscale): what the device really runs, so nue_upscale_list can say per machine why a provider is or is not usable.
// All [any] thread and cheap: no GPU object is created, no library is loaded.
#ifndef NUE_UPSCALE_PROBE_UTIL_H
#define NUE_UPSCALE_PROBE_UTIL_H

#include "nue/gfx.h"
#include "nue/upscale.h"

#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace nueup {

constexpr uint32_t kPciAmd = 0x1002, kPciNvidia = 0x10DE, kPciIntel = 0x8086, kPciQualcomm = 0x5143;

struct DeviceFacts {
    bool live = false;                       // a real renderer is initialised (not NOOP)
    nue_renderer renderer = NUE_RENDERER_NOOP;
    uint32_t vendor = 0;                     // PCI vendor id, 0 unknown
    bool compute = false;                    // compute shaders (bgfx caps)
};

inline DeviceFacts device_facts(nue_gfx gfx) {
    DeviceFacts f;
    if (!gfx) return f;
    nue_gfx_native n;
    std::memset(&n, 0, sizeof(n));
    n.struct_size = sizeof(n);
    if (NUE_FAILED(nue_gfx_get_native(gfx, &n))) return f;
    f.renderer = n.renderer;
    if (!n.bgfx_initialized || n.renderer == NUE_RENDERER_NOOP) return f;
    f.live = true;
    nue_gfx_caps caps;
    std::memset(&caps, 0, sizeof(caps));
    caps.struct_size = sizeof(caps);
    if (NUE_SUCCEEDED(nue_gfx_get_caps(gfx, &caps))) {
        f.vendor = caps.vendor_id;
        f.compute = caps.compute != NUE_FALSE;
    }
    return f;
}

inline bool renderer_in(nue_renderer r, uint32_t mask) { return (mask & (1u << r)) != 0; }

// True when `name` exists in the directory of the running executable (where a game ships vendor runtimes). Never loads it.
inline bool runtime_next_to_exe(const char* name) {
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

// "needs D3D12 or Vulkan (this device: OpenGL ES)" when a live renderer is outside `mask`; returns false (and writes nothing) otherwise.
inline bool reason_wrong_renderer(const DeviceFacts& f, uint32_t mask, const char* needs, nue_upscaler_info* info) {
    if (!f.live || renderer_in(f.renderer, mask)) return false;
    std::snprintf(info->reason, sizeof(info->reason), "needs %s (this device runs %s)", needs, nue_renderer_name(f.renderer));
    return true;
}

}  // namespace nueup

#endif
