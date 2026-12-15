/*
 * NUE engine - upscaling and frame generation (spatial and temporal upscalers, frame generation) behind one interface.
 * Design, what each kind needs, licensing and the plan: docs/UPSCALING.md. Status (0.1.6): this header, the provider registry and the quality/jitter
 * rules are real and tested; the only provider that ships in the core is NUE_UPSCALER_NONE. Spatial shaders, FSR 2/3/4, XeSS and DLSS arrive as providers
 * (gfx session, optional plugin modules): nue_upscale_list says what this machine can really use and why something is not available.
 *
 * Use
 *   1. nue_upscale_list(gfx, ...) -> pick a provider (or NUE_UPSCALER_AUTO).
 *   2. nue_upscale_create(gfx, &desc, &up): desc has the output size (the backbuffer pixels), the quality mode and, optionally, frame generation.
 *   3. nue_upscale_get_render_size(up, &w, &h): draw the scene at THAT size into your own render targets.
 *   4. Every frame of a temporal provider: add nue_upscale_get_jitter(up, frame, &x, &y) to the projection (in render pixels, -0.5..0.5), render, then
 *      nue_upscale_dispatch(up, &inputs) before nue_gfx_present. Spatial providers ignore jitter, depth and motion.
 *   5. Output size or quality changes: nue_upscale_set_output_size / nue_upscale_set_quality, then read the render size again (the render targets are yours).
 *
 * Texture handles in nue_upscale_inputs are bgfx texture handle indexes (bgfx::TextureHandle::idx) as uint32_t; NUE_UPSCALE_NO_TEXTURE means "not given".
 * Providers never keep an input texture beyond the dispatch call.
 *
 * Threads: create/destroy/set/get/list are [any]; nue_upscale_dispatch is [render] (the thread that created the nue_gfx). A handle belongs to one nue_gfx and is
 * destroyed with it (NUE_GFX_NOTIFY_DESTROYING); after NUE_GFX_NOTIFY_DEVICE_RESET the provider rebuilds its GPU resources on the next dispatch.
 */
#ifndef NUE_UPSCALE_H
#define NUE_UPSCALE_H

#include "nue/base.h"
#include "nue/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum nue_upscaler {
    NUE_UPSCALER_AUTO = 0,          /* the best available provider whose inputs the application declared it provides (nue_upscale_desc.provides); falls back to NONE */
    NUE_UPSCALER_NONE,              /* no upscaling: the scene is drawn at the output size (always available) */
    NUE_UPSCALER_BILINEAR,          /* spatial, built-in shaders */
    NUE_UPSCALER_BICUBIC,           /* Catmull-Rom */
    NUE_UPSCALER_LANCZOS,
    NUE_UPSCALER_CAS,               /* AMD FidelityFX Contrast Adaptive Sharpening (sharpen only, render size == output size) */
    NUE_UPSCALER_FSR1,              /* AMD FidelityFX Super Resolution 1: EASU + RCAS, spatial */
    NUE_UPSCALER_NIS,               /* NVIDIA Image Scaling, spatial */
    NUE_UPSCALER_FSR2,              /* temporal */
    NUE_UPSCALER_FSR3,              /* temporal + frame generation */
    NUE_UPSCALER_FSR4,              /* temporal, machine learning (Radeon RDNA4) */
    NUE_UPSCALER_XESS,              /* Intel XeSS 1.x / 2.x, temporal (+ XeSS frame generation) */
    NUE_UPSCALER_DLSS,              /* NVIDIA DLSS super resolution (+ frame generation), RTX GPUs */
    NUE_UPSCALER_ARM_ASR,           /* (0.1.12) Arm Accuracy Super Resolution: temporal, derived from FSR 2, fp16 path for mobile GPUs */
    NUE_UPSCALER_METALFX_SPATIAL,   /* (0.1.12) Apple MetalFX MTLFXSpatialScaler (macOS / iOS, Metal renderer only) */
    NUE_UPSCALER_METALFX_TEMPORAL,  /* (0.1.12) Apple MetalFX MTLFXTemporalScaler (macOS / iOS, Metal renderer only) */
    NUE_UPSCALER_SGSR1,             /* (0.1.13) Qualcomm Snapdragon Game Super Resolution 1: spatial, one pass */
    NUE_UPSCALER_SGSR2,             /* (0.1.13) Qualcomm Snapdragon Game Super Resolution 2: temporal */
    NUE_UPSCALER_ANF,               /* (0.1.13) Qualcomm Adreno Neural Fusion: machine learning super resolution (Android + Adreno only) */
    NUE_UPSCALER_PLUGIN_BASE = 0x1000   /* providers of third parties register ids from here (nue_internal_register_upscaler) */
} nue_upscaler;

typedef enum nue_upscale_quality {
    NUE_UPSCALE_NATIVE_AA = 0,      /* 1.0x: anti-aliasing at the output size (DLAA, native FSR, XeSS native) */
    NUE_UPSCALE_ULTRA_QUALITY,      /* 1.3x */
    NUE_UPSCALE_QUALITY,            /* 1.5x */
    NUE_UPSCALE_BALANCED,           /* 1.7x */
    NUE_UPSCALE_PERFORMANCE,        /* 2.0x */
    NUE_UPSCALE_ULTRA_PERFORMANCE,  /* 3.0x */
    NUE_UPSCALE_CUSTOM              /* nue_upscale_desc.custom_scale: output size / render size, 1.0 .. 4.0 */
} nue_upscale_quality;

typedef enum nue_framegen_mode {
    NUE_FRAMEGEN_OFF = 0,
    NUE_FRAMEGEN_X2,                /* one generated frame per rendered frame */
    NUE_FRAMEGEN_X3,
    NUE_FRAMEGEN_X4                 /* multi frame generation (DLSS 4 class hardware) */
} nue_framegen_mode;

/* nue_upscaler_info.caps */
enum {
    NUE_UPSCALE_CAP_SPATIAL        = 1u << 0,   /* works from the colour image alone */
    NUE_UPSCALE_CAP_TEMPORAL       = 1u << 1,   /* accumulates over frames */
    NUE_UPSCALE_CAP_NEEDS_DEPTH    = 1u << 2,   /* nue_upscale_inputs.depth is required */
    NUE_UPSCALE_CAP_NEEDS_MOTION   = 1u << 3,   /* motion vectors required */
    NUE_UPSCALE_CAP_NEEDS_JITTER   = 1u << 4,   /* the projection must be jittered with nue_upscale_get_jitter */
    NUE_UPSCALE_CAP_NEEDS_EXPOSURE = 1u << 5,   /* an exposure texture or nue_upscale_inputs.exposure_value */
    NUE_UPSCALE_CAP_SHARPEN        = 1u << 6,   /* nue_upscale_desc.sharpness is honoured */
    NUE_UPSCALE_CAP_FRAME_GEN      = 1u << 7,   /* max_framegen >= X2 */
    NUE_UPSCALE_CAP_HDR            = 1u << 8,
    NUE_UPSCALE_CAP_REACTIVE_MASK  = 1u << 9,   /* nue_upscale_inputs.reactive is used */
    NUE_UPSCALE_CAP_ML             = 1u << 10   /* runs a neural network (needs the matching hardware path) */
};

typedef struct nue_upscaler_info {
    uint32_t struct_size;
    nue_upscaler id;
    char name[32];                  /* "FSR 3", "DLSS", "Bilinear" */
    char version[32];               /* the linked release, "3.1.0"; empty for built-in shaders */
    uint32_t caps;                  /* NUE_UPSCALE_CAP_* */
    uint32_t renderers;             /* bit (1u << nue_renderer) for each renderer the provider works on */
    nue_framegen_mode max_framegen; /* NUE_FRAMEGEN_OFF when the provider has no frame generation */
    nue_bool available;             /* usable on this machine now */
    char reason[96];                /* when !available: why ("no RTX GPU", "module not installed"); when available with a caveat, the caveat */
    uint32_t reserved[4];
} nue_upscaler_info;

enum {
    NUE_UPSCALE_HDR              = 1u << 0,   /* colour is HDR (scene-referred, linear) */
    NUE_UPSCALE_INVERTED_DEPTH   = 1u << 1,   /* depth 1 = near */
    NUE_UPSCALE_INFINITE_FAR     = 1u << 2,   /* far plane at infinity (nue_upscale_inputs.far_z ignored) */
    NUE_UPSCALE_LOW_RES_MOTION   = 1u << 3,   /* motion vectors are at the render size (default: they are, this flag says they are at the OUTPUT size instead) */
    NUE_UPSCALE_AUTO_EXPOSURE    = 1u << 4    /* the provider computes the exposure; nue_upscale_inputs.exposure is not needed */
};

typedef struct nue_upscale_desc {
    uint32_t struct_size;
    nue_upscaler upscaler;          /* AUTO or a provider id */
    nue_upscale_quality quality;
    float custom_scale;             /* NUE_UPSCALE_CUSTOM only */
    int32_t output_width, output_height;    /* the backbuffer in pixels; follow NUE_GFX_NOTIFY_RESIZED with nue_upscale_set_output_size */
    uint32_t flags;                 /* NUE_UPSCALE_* */
    uint32_t provides;              /* NUE_UPSCALE_CAP_NEEDS_DEPTH | _MOTION | _JITTER | _EXPOSURE the application can supply; 0 = only the colour image (spatial providers) */
    float sharpness;                /* 0..1, providers with NUE_UPSCALE_CAP_SHARPEN */
    nue_framegen_mode framegen;     /* OFF, or at most the provider's max_framegen */
    uint32_t reserved[4];
} nue_upscale_desc;

#define NUE_UPSCALE_NO_TEXTURE 0xFFFFFFFFu
/* nue_upscale_inputs.output only: the provider writes straight into the backbuffer of the nue_gfx (a bgfx view without framebuffer) instead of a texture of the application. */
#define NUE_UPSCALE_OUTPUT_BACKBUFFER 0xFFFFFFFEu

enum { NUE_UPSCALE_RESET_HISTORY = 1u << 0 };   /* nue_upscale_inputs.flags: camera cut, teleport, resize: drop the accumulated frames */

typedef struct nue_upscale_inputs {
    uint32_t struct_size;
    uint32_t flags;                 /* NUE_UPSCALE_RESET_HISTORY */
    uint32_t color;                 /* render size, required */
    uint32_t depth;                 /* render size */
    uint32_t motion;                /* motion vectors in pixels (current minus previous position), render size */
    uint32_t exposure;              /* 1x1 exposure texture */
    uint32_t reactive;              /* reactive / transparency mask */
    uint32_t output;                /* output size, required: written by the provider */
    float jitter_x, jitter_y;       /* the jitter that was applied this frame (what nue_upscale_get_jitter returned) */
    float exposure_value;           /* when no exposure texture; 0 = 1.0 */
    float delta_time_ms;            /* time since the previous dispatch */
    float near_z, far_z, fov_y_radians;
    uint32_t reserved[4];
    /* appended in 0.1.10 (a caller compiled against 0.1.9 has them as 0: the core copies the inputs into a full-size struct before calling the provider) */
    int32_t output_x, output_y;     /* top-left corner of the destination inside `output` (the texture or NUE_UPSCALE_OUTPUT_BACKBUFFER); the size is
                                       nue_upscale_desc.output_width/height, so the provider draws into that rectangle only (a letterbox). 0, 0 = the whole target. Must be >= 0 */
    /* appended in 0.1.11 */
    int32_t color_width, color_height;   /* the real size of the `color` texture when it differs from nue_upscale_get_render_size (a game that picks its own resolution,
                                       a CUSTOM scale rounded by a pixel). 0, 0 = the handle's render size. Spatial providers accept any size; temporal ones need it equal
                                       to the render size and the core refuses the dispatch (NUE_ERR_INVALID_ARGUMENT) when it is not. Must be >= 0 */
} nue_upscale_inputs;

typedef struct nue_upscale_stats {
    uint32_t struct_size;
    uint32_t frames_rendered;       /* dispatch calls */
    uint32_t frames_generated;      /* frames the frame generation created */
    float gpu_ms;                   /* last dispatch, 0 when unknown */
    uint32_t reserved[4];
} nue_upscale_stats;

NUE_DEFINE_HANDLE(nue_upscale);

/* ---- menu helper (0.1.8): what a game's graphics menu needs, so every game builds the same switch ----------------------------------------------------
 * The menu itself belongs to the game. It lists nue_upscale_list (names, availability, reasons), lets the player pick a provider / quality / frame generation, saves
 * the choice with nue_upscale_settings_save and, at the next start, nue_upscale_create_from_settings recreates it on THIS device: a saved provider that is not available
 * here (another GPU, another platform, a missing runtime) falls back like AUTO, and nue_upscale_get_info says which one was really chosen (show "FSR 1 (DLSS not available: ...)").
 * Config keys (nue_config_*): gfx.upscale.upscaler (nue_upscaler_key), gfx.upscale.quality (nue_upscale_quality_name), gfx.upscale.custom_scale, gfx.upscale.sharpness,
 * gfx.upscale.framegen (nue_framegen_name). Missing or unknown values read as AUTO, QUALITY, 1.5, 0.5, off. Persisting to disk is nue_config_save. */
typedef struct nue_upscale_settings {
    uint32_t struct_size;
    nue_upscaler upscaler;          /* AUTO allowed */
    nue_upscale_quality quality;
    float custom_scale;             /* NUE_UPSCALE_CUSTOM */
    float sharpness;                /* 0..1 */
    nue_framegen_mode framegen;
    uint32_t reserved[4];
} nue_upscale_settings;

NUE_API nue_result NUE_CALL nue_upscale_settings_load(nue_upscale_settings* out);
NUE_API nue_result NUE_CALL nue_upscale_settings_save(const nue_upscale_settings* settings);
/* output_width/height: the backbuffer pixels; provides / flags as in nue_upscale_desc. Never fails because the saved provider is unavailable; the frame generation level is
 * lowered to what the chosen provider offers. */
NUE_API nue_result NUE_CALL nue_upscale_create_from_settings(nue_gfx gfx, const nue_upscale_settings* settings, int32_t output_width, int32_t output_height,
                                                             uint32_t provides, uint32_t flags, nue_upscale* out);
/* Stable lower-case keys for config files and menus ("fsr1", "quality", "x2"); and the way back (NUE_UPSCALER_AUTO / NUE_UPSCALE_QUALITY / NUE_FRAMEGEN_OFF when unknown). */
NUE_API const char* NUE_CALL nue_upscaler_key(nue_upscaler upscaler);
NUE_API const char* NUE_CALL nue_upscale_quality_name(nue_upscale_quality quality);
NUE_API const char* NUE_CALL nue_framegen_name(nue_framegen_mode mode);
NUE_API nue_upscaler NUE_CALL nue_upscaler_from_key(const char* key);
NUE_API nue_upscale_quality NUE_CALL nue_upscale_quality_from_name(const char* name);
NUE_API nue_framegen_mode NUE_CALL nue_framegen_from_name(const char* name);

/* The providers registered for this gfx and whether each is available. Always lists NONE first. [any] */
NUE_API nue_result NUE_CALL nue_upscale_list(nue_gfx gfx, nue_upscaler_info* infos, uint32_t capacity, uint32_t* out_count);
NUE_API const char* NUE_CALL nue_upscaler_name(nue_upscaler upscaler);
/* NUE_ERR_UNSUPPORTED when the chosen provider is not available (nue_upscale_list says why) or the requested frame generation is beyond it; NUE_ERR_INVALID_ARGUMENT
 * when it needs inputs that `provides` lacks. AUTO never fails for those reasons (it falls back to NONE) and lowers `framegen` to what the provider it ended on offers. [any] */
NUE_API nue_result NUE_CALL nue_upscale_create(nue_gfx gfx, const nue_upscale_desc* desc, nue_upscale* out);
NUE_API void NUE_CALL nue_upscale_destroy(nue_upscale up);
NUE_API nue_result NUE_CALL nue_upscale_get_info(nue_upscale up, nue_upscaler_info* out);
/* The size the scene must be drawn at: output size divided by the quality factor (rounded, at least 1x1; NONE and NATIVE_AA give the output size). */
NUE_API nue_result NUE_CALL nue_upscale_get_render_size(nue_upscale up, int32_t* out_width, int32_t* out_height);
NUE_API nue_result NUE_CALL nue_upscale_set_output_size(nue_upscale up, int32_t width, int32_t height);
NUE_API nue_result NUE_CALL nue_upscale_set_quality(nue_upscale up, nue_upscale_quality quality, float custom_scale);
NUE_API nue_result NUE_CALL nue_upscale_set_framegen(nue_upscale up, nue_framegen_mode mode);
/* The scale factor of a quality mode (1.5 for QUALITY); custom_scale is used for NUE_UPSCALE_CUSTOM. */
NUE_API float NUE_CALL nue_upscale_quality_scale(nue_upscale_quality quality, float custom_scale);
/* Number of distinct jitter positions for the current scale (8 * scale^2, as the FSR documentation recommends) and the sub-pixel offset of a frame
 * (Halton 2,3, in render pixels, -0.5..0.5; the provider that needs another sequence documents it). Spatial providers return 0 and (0, 0). */
NUE_API uint32_t NUE_CALL nue_upscale_get_jitter_phase_count(nue_upscale up);
NUE_API nue_result NUE_CALL nue_upscale_get_jitter(nue_upscale up, uint32_t frame_index, float* out_x, float* out_y);
/* Runs the upscaler: reads the render-size inputs, writes `output`. Missing inputs the provider needs: NUE_ERR_INVALID_ARGUMENT naming the input. [render] */
NUE_API nue_result NUE_CALL nue_upscale_dispatch(nue_upscale up, const nue_upscale_inputs* inputs);
NUE_API nue_result NUE_CALL nue_upscale_get_stats(nue_upscale up, nue_upscale_stats* out);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* NUE_UPSCALE_H */
