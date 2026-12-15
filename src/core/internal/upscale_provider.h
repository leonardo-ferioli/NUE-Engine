/*
 * Upscaler providers (internal contract, include/nue/upscale.h is the public side).
 *
 * A provider is a static table: built-in spatial shaders (gfx session) or an optional plugin module (FSR 2/3/4, XeSS, DLSS). Register it once, before the
 * first nue_upscale_list / nue_upscale_create that should see it (registration survives nue_shutdown; the table must stay valid for the process lifetime).
 * The core owns quality factors, render size, jitter, frame counting, input validation and the handle; the provider owns the GPU work.
 *
 *   probe        [any]    fill info.caps, renderers, max_framegen, version, available and (when not available) reason; id and name are already set.
 *   create       [any]    the core validated the descriptor and gives the render size; out_impl is the provider's state.
 *   configure    [any]    output size, quality (render size) or frame generation changed: the provider resizes its resources (lazily is fine).
 *   dispatch     [render] the inputs already satisfy the caps; run the upscaler. A provider whose dispatch returns NUE_OK_NOOP leaves the output untouched.
 *   stats        [any]    optional: gpu_ms / frames_generated.
 *   quality_scale          optional: refine the shared factor of a quality mode for this provider (e.g. XeSS Balanced is 2.0x, not 1.7x).
 * NUE_GFX_NOTIFY_DEVICE_RESET: the core does not call the provider; it rebuilds its GPU resources on its next dispatch (gfx generation changed).
 */
#ifndef NUE_INTERNAL_UPSCALE_PROVIDER_H
#define NUE_INTERNAL_UPSCALE_PROVIDER_H

#include "nue/upscale.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nue_upscaler_ops {
    uint32_t struct_size;
    nue_upscaler id;                    /* a nue_upscaler value (NUE_UPSCALER_PLUGIN_BASE + n for third parties) */
    const char* name;
    void (*probe)(nue_gfx gfx, nue_upscaler_info* info);
    nue_result (*create)(nue_gfx gfx, const nue_upscale_desc* desc, int32_t render_width, int32_t render_height, void** out_impl);
    void (*destroy)(void* impl);
    nue_result (*configure)(void* impl, const nue_upscale_desc* desc, int32_t render_width, int32_t render_height);
    nue_result (*dispatch)(void* impl, const nue_upscale_inputs* inputs);
    nue_result (*stats)(void* impl, nue_upscale_stats* out);
    float (*quality_scale)(nue_upscale_quality quality, float custom_scale);
} nue_upscaler_ops;

/* The providers that ship inside libnue (src/upscale); the core reads this table when its registry is created. A build without the module returns an empty table. */
const nue_upscaler_ops* const* nue_upscale_builtin_providers(uint32_t* out_count);

/* NUE_ERR_ALREADY_EXISTS when the id is taken, NUE_ERR_INVALID_ARGUMENT for a malformed table. [any] */
nue_result nue_internal_register_upscaler(const nue_upscaler_ops* ops);
/* Test hook: forget every provider registered after the built-in NONE. */
void nue_internal_reset_upscalers(void);

#ifdef __cplusplus
}
#endif

#endif
