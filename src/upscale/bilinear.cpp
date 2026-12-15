// BILINEAR: the template of a built-in spatial provider, and today a placeholder. It is registered so that nue_upscale_list shows what is planned and why it is not
// usable yet; create/dispatch refuse. To make it real: draw a full-screen triangle with the bilinear shader from the render-size colour texture into `output`
// (bgfx view + program, owned by the gfx module; the module's access point is what the gfx session provides), then flip `available` in probe().
#include "internal/upscale_provider.h"

#include <cstdio>

namespace nueup {
namespace {

void probe(nue_gfx, nue_upscaler_info* info) {
    info->caps = NUE_UPSCALE_CAP_SPATIAL;
    info->renderers = 0xFFFFFFFFu & ~(1u << NUE_RENDERER_NOOP);
    info->max_framegen = NUE_FRAMEGEN_OFF;
    info->available = NUE_FALSE;
    std::snprintf(info->reason, sizeof(info->reason), "planned: needs the gfx module's bgfx view access (docs/UPSCALING.md section 5)");
}

nue_result create(nue_gfx, const nue_upscale_desc*, int32_t, int32_t, void**) { return NUE_ERR_UNSUPPORTED; }
nue_result dispatch(void*, const nue_upscale_inputs*) { return NUE_ERR_UNSUPPORTED; }

}  // namespace

extern const nue_upscaler_ops kBilinear;
const nue_upscaler_ops kBilinear = {sizeof(nue_upscaler_ops), NUE_UPSCALER_BILINEAR, "Bilinear", probe, create, nullptr, nullptr, dispatch, nullptr, nullptr};

}  // namespace nueup
