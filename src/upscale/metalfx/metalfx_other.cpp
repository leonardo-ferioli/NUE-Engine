// METALFX_SPATIAL / METALFX_TEMPORAL outside Apple platforms: registered so that nue_upscale_list shows them with the reason (MetalFX.framework is Apple's,
// macOS 13 / iOS 16 and later with the Metal renderer). The Apple implementation is metalfx.mm.
#if !defined(__APPLE__)
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"

#include <cstdio>

namespace nueup {

extern const uint32_t kTemporalCaps;   // vendor_runtime.cpp

namespace {

void probe_common(nue_upscaler_info* info) {
    info->renderers = 1u << NUE_RENDERER_METAL;
    info->max_framegen = NUE_FRAMEGEN_OFF;
    info->available = NUE_FALSE;
    std::snprintf(info->reason, sizeof(info->reason), "Apple MetalFX: macOS 13 / iOS 16 or later with the Metal renderer only");
}
void spatial_probe(nue_gfx, nue_upscaler_info* info) {
    info->caps = NUE_UPSCALE_CAP_SPATIAL | NUE_UPSCALE_CAP_HDR;
    probe_common(info);
}
void temporal_probe(nue_gfx, nue_upscaler_info* info) {
    info->caps = (kTemporalCaps & ~(NUE_UPSCALE_CAP_REACTIVE_MASK | NUE_UPSCALE_CAP_NEEDS_EXPOSURE)) | NUE_UPSCALE_CAP_ML;
    probe_common(info);
}
nue_result refuse(nue_gfx, const nue_upscale_desc* desc, int32_t, int32_t, void**) {
    return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s': Apple platforms only (MetalFX)", nue_upscaler_name(desc->upscaler));
}
nue_result refuse_dispatch(void*, const nue_upscale_inputs*) { return NUE_ERR_UNSUPPORTED; }

}  // namespace

extern const nue_upscaler_ops kMetalFxSpatial, kMetalFxTemporal;
const nue_upscaler_ops kMetalFxSpatial = {sizeof(nue_upscaler_ops), NUE_UPSCALER_METALFX_SPATIAL, "MetalFX Spatial", spatial_probe, refuse, nullptr, nullptr,
                                          refuse_dispatch, nullptr, nullptr};
const nue_upscaler_ops kMetalFxTemporal = {sizeof(nue_upscaler_ops), NUE_UPSCALER_METALFX_TEMPORAL, "MetalFX Temporal", temporal_probe, refuse, nullptr,
                                           nullptr, refuse_dispatch, nullptr, nullptr};

}  // namespace nueup
#endif
