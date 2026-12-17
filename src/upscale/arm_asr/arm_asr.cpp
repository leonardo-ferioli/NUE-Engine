// ARM_ASR: Arm Accuracy Super Resolution 25.06 (temporal upscaler derived from AMD FSR 2.2.2; accuracy-super-resolution-generic-library 0501f490, MIT) on
// bgfx compute. The passes are Arm's shader code (arm_asr/ffxm, unchanged) behind NUE's callbacks (ffxm_fsr2_callbacks_bgfx.h) and compute wrappers
// (arm_asr/shaders: Arm's fragment passes run as compute shaders that store Arm's output structs into images); this file is the host side of Arm's
// ffxm_fsr2.cpp fsr2Dispatch written for bgfx, the same way fsr2/fsr2.cpp ports AMD's: internal resources (Arm's formats per shader preset) with ping-pong
// by frame parity, clears on reset, the constant buffers, the dispatch sequence and sizes. Arm ASR writes NUE's own RGBA16F output; a final draw copies it
// into the caller's target (texture or back buffer, at output_x / output_y).
//
// Shader quality presets (Arm's FFXM_FSR2_OPTION_SHADER_OPT_*): NATIVE_AA / ULTRA_QUALITY / QUALITY / CUSTOM -> Quality, BALANCED -> Balanced,
// PERFORMANCE / ULTRA_PERFORMANCE -> Performance. Arm's experimental Ultra Performance preset is not ported. The render scale is NUE's
// (nue_upscale_quality_scale). Performance always runs Arm's HDR-colour permutation: in Arm's LDR permutation its accumulate pass lerps the linear history
// towards the tonemapped upsampled colour (ffxm_fsr2_accumulate.h Accumulate(): only the HDR path tonemaps the history and inverts the result), which
// darkened this module's test scene (0.166 mean error after 48 frames against 0.075 after one); LDR colour is valid input of the HDR path. fp16: D3D11 /
// D3D12 run Arm's fp16 path (FFXM_HALF 1 with min16float); Vulkan / Metal run Arm's fp32 path (glslang cannot compile the fp16 one, shaders/asr_pass.sh),
// which only supports the Quality preset: every quality mode uses Quality there.
//
// Inputs (nue_upscale_inputs) as FSR 2: colour (LDR, or HDR linear with NUE_UPSCALE_HDR), depth (device depth, 0 = near; 1 = near with
// NUE_UPSCALE_INVERTED_DEPTH), motion vectors in render pixels (current minus previous position: the scale is -1 / render size), jitter in render pixels as
// nue_upscale_get_jitter gives it, optional exposure texture / exposure_value / NUE_UPSCALE_AUTO_EXPOSURE, optional reactive mask, sharpness -> RCAS.
// Renderers: D3D11, D3D12, Vulkan (verified offscreen) and Metal (compiled, never run here). Views 240..246 (docs/GFX.md section 10): one per pass, then
// the copy. Threads and lifetime as fsr2.cpp: GPU objects live on the render thread, destroy() from another thread parks them; a new device generation
// recreates them.
//
// Host-side constants and formulas follow Arm's ffxm_fsr2.cpp (Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited;
// MIT licence: arm_asr/ffxm/LICENSE.txt).
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "../probe_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#if defined(NUE_HAS_GFX)
#include <bgfx/bgfx.h>

#include "ffxm/ffxm_fsr2_maximum_bias.h"
#include "shaders/generated/cs_asr_luminance_pyramid.bin.h"
#include "shaders/generated/cs_asr_reconstruct_previous_depth.bin.h"
#include "shaders/generated/cs_asr_reconstruct_previous_depth_hdr.bin.h"
#include "shaders/generated/cs_asr_reconstruct_previous_depth_inv.bin.h"
#include "shaders/generated/cs_asr_reconstruct_previous_depth_hdr_inv.bin.h"
#include "shaders/generated/cs_asr_depth_clip.bin.h"
#include "shaders/generated/cs_asr_depth_clip_inv.bin.h"
#include "shaders/generated/cs_asr_depth_clip_perf.bin.h"
#include "shaders/generated/cs_asr_depth_clip_perf_inv.bin.h"
#include "shaders/generated/cs_asr_lock.bin.h"
#include "shaders/generated/cs_asr_lock_inv.bin.h"
#include "shaders/generated/cs_asr_accumulate.bin.h"
#include "shaders/generated/cs_asr_accumulate_hdr.bin.h"
#include "shaders/generated/cs_asr_accumulate_bal.bin.h"
#include "shaders/generated/cs_asr_accumulate_bal_hdr.bin.h"
#include "shaders/generated/cs_asr_accumulate_perf_hdr.bin.h"
#include "shaders/generated/cs_asr_rcas.bin.h"
#include "../shaders/generated/vs_upscale.bin.h"
#include "../shaders/generated/fs_bilinear.bin.h"
#endif

namespace nueup {

extern const uint32_t kTemporalCaps;   // vendor_runtime.cpp

namespace {

constexpr uint32_t kAsrRenderers = (1u << NUE_RENDERER_D3D11) | (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN) | (1u << NUE_RENDERER_METAL);

// Arm's shader quality presets (FfxmFsr2ShaderQualityMode without Ultra Performance)
enum Preset { PRESET_QUALITY, PRESET_BALANCED, PRESET_PERFORMANCE, PRESET_COUNT };

#if defined(NUE_HAS_GFX)
Preset preset_for(const nue_upscale_desc& d) {
    switch (d.quality) {
        case NUE_UPSCALE_BALANCED: return PRESET_BALANCED;
        case NUE_UPSCALE_PERFORMANCE:
        case NUE_UPSCALE_ULTRA_PERFORMANCE: return PRESET_PERFORMANCE;
        default: return PRESET_QUALITY;   // NATIVE_AA, ULTRA_QUALITY, QUALITY, CUSTOM (Arm's reference preset at any scale)
    }
}

// Arm's fp16 path (and with it the Balanced / Performance presets) runs where the shaders were built with FFXM_HALF 1: the Direct3D profiles.
bool fp16_renderer(nue_renderer r) { return r == NUE_RENDERER_D3D11 || r == NUE_RENDERER_D3D12; }
#endif

void asr_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps | NUE_UPSCALE_CAP_SHARPEN;   // LDR and HDR permutations
    info->renderers = kAsrRenderers;
    info->max_framegen = NUE_FRAMEGEN_OFF;
    info->available = NUE_FALSE;
    std::snprintf(info->version, sizeof(info->version), "25.06");
#if defined(NUE_HAS_GFX)
    const DeviceFacts f = device_facts(gfx);
    if (!f.live) {
        std::snprintf(info->reason, sizeof(info->reason), "needs a live GPU renderer (D3D11/12, Vulkan or Metal)");
        return;
    }
    if (reason_wrong_renderer(f, kAsrRenderers, "D3D11/12, Vulkan or Metal", info)) return;
    if (!f.compute) {
        std::snprintf(info->reason, sizeof(info->reason), "needs compute shaders (%s has none here)", nue_renderer_name(f.renderer));
        return;
    }
    info->available = NUE_TRUE;
    if (fp16_renderer(f.renderer))
        std::snprintf(info->reason, sizeof(info->reason), "fp16; needs depth, motion vectors, jitter; objects without motion ghost");
    else
        std::snprintf(info->reason, sizeof(info->reason), "fp32, Quality preset here; needs depth, motion vectors, jitter");
#else
    (void)gfx;
    std::snprintf(info->reason, sizeof(info->reason), "libnue built without the graphics module (NUE_WITH_GFX=OFF)");
#endif
}

#if defined(NUE_HAS_GFX)

enum Pass { P_LUMINANCE, P_RECONSTRUCT, P_DEPTH_CLIP, P_LOCK, P_ACCUMULATE, P_RCAS, P_COUNT };
constexpr bgfx::ViewId kViewFirst = 240;   // 240..245 passes, 246 copy

struct Blobs {
    const uint8_t *dxbc, *dxil, *spv, *mtl;
    uint32_t dxbc_n, dxil_n, spv_n, mtl_n;
};
#define NUE_ASR_BLOBS(n) {n##_dxbc, n##_dxil, n##_spv, n##_mtl, sizeof(n##_dxbc), sizeof(n##_dxil), sizeof(n##_spv), sizeof(n##_mtl)}
// The permutations (HDR: FFXM_FSR2_OPTION_HDR_COLOR_INPUT, INV: FFXM_FSR2_OPTION_INVERTED_DEPTH, the presets); a pass whose Arm code does not read an
// option shares its blob. Balanced and Quality share the depth clip pass (Arm's only change there is the Performance preset's tonemapped RGBA8 colour).
const Blobs kLuminance = NUE_ASR_BLOBS(cs_asr_luminance_pyramid);
const Blobs kReconstruct[2][2] = {   // [hdr][inv]
    {NUE_ASR_BLOBS(cs_asr_reconstruct_previous_depth), NUE_ASR_BLOBS(cs_asr_reconstruct_previous_depth_inv)},
    {NUE_ASR_BLOBS(cs_asr_reconstruct_previous_depth_hdr), NUE_ASR_BLOBS(cs_asr_reconstruct_previous_depth_hdr_inv)}};
const Blobs kDepthClip[2][2] = {   // [performance][inv]
    {NUE_ASR_BLOBS(cs_asr_depth_clip), NUE_ASR_BLOBS(cs_asr_depth_clip_inv)},
    {NUE_ASR_BLOBS(cs_asr_depth_clip_perf), NUE_ASR_BLOBS(cs_asr_depth_clip_perf_inv)}};
const Blobs kLock[2] = {NUE_ASR_BLOBS(cs_asr_lock), NUE_ASR_BLOBS(cs_asr_lock_inv)};
const Blobs kAccumulate[PRESET_COUNT][2] = {   // [preset][hdr]; Performance runs with HDR colour input only (see the top of this file)
    {NUE_ASR_BLOBS(cs_asr_accumulate), NUE_ASR_BLOBS(cs_asr_accumulate_hdr)},
    {NUE_ASR_BLOBS(cs_asr_accumulate_bal), NUE_ASR_BLOBS(cs_asr_accumulate_bal_hdr)},
    {NUE_ASR_BLOBS(cs_asr_accumulate_perf_hdr), NUE_ASR_BLOBS(cs_asr_accumulate_perf_hdr)}};
const Blobs kRcas = NUE_ASR_BLOBS(cs_asr_rcas);
const Blobs kCopyVs = NUE_ASR_BLOBS(vs_upscale);
const Blobs kCopyFs = NUE_ASR_BLOBS(fs_bilinear);
#undef NUE_ASR_BLOBS

const Blobs& pass_blobs(int pass, Preset preset, bool hdr, bool inv) {
    switch (pass) {
        case P_RECONSTRUCT: return kReconstruct[hdr][inv];
        case P_DEPTH_CLIP: return kDepthClip[preset == PRESET_PERFORMANCE][inv];
        case P_LOCK: return kLock[inv];
        case P_ACCUMULATE: return kAccumulate[preset][hdr];
        case P_RCAS: return kRcas;
        default: return kLuminance;
    }
}

bgfx::ShaderHandle make_shader(const Blobs& b) {
    const uint8_t* p = nullptr;
    uint32_t n = 0;
    switch (bgfx::getRendererType()) {
        case bgfx::RendererType::Direct3D11: p = b.dxbc; n = b.dxbc_n; break;
        case bgfx::RendererType::Direct3D12: p = b.dxil; n = b.dxil_n; break;
        case bgfx::RendererType::Vulkan: p = b.spv; n = b.spv_n; break;
        case bgfx::RendererType::Metal: p = b.mtl; n = b.mtl_n; break;
        default: return BGFX_INVALID_HANDLE;
    }
    if (n <= 1) return BGFX_INVALID_HANDLE;   // a 1-byte placeholder: this permutation is not built for this profile (compile_shaders.ps1)
    return bgfx::createShader(bgfx::makeRef(p, n));
}

// The SRV names of ffxm_fsr2_callbacks_bgfx.h (bgfx sampler uniforms).
enum Srv {
    S_COLOR, S_MOTION, S_DEPTH, S_EXPOSURE, S_AUTO_EXPOSURE, S_REACTIVE, S_TC, S_RECON_DEPTH, S_DILATED_MV, S_PREV_DILATED_MV, S_DILATED_DEPTH, S_UPSCALED,
    S_LOCK_STATUS, S_LOCK_INPUT_LUMA, S_PREPARED, S_LUMA_HISTORY, S_RCAS_INPUT, S_MIPS, S_MAX_BIAS, S_DILATED_REACTIVE, S_TEMPORAL_REACTIVE, S_COPY, S_COUNT
};
const char* const kSrvNames[S_COUNT] = {
    "r_input_color_jittered", "r_input_motion_vectors", "r_input_depth", "r_input_exposure", "r_auto_exposure", "r_reactive_mask",
    "r_transparency_and_composition_mask", "r_reconstructed_previous_nearest_depth", "r_dilated_motion_vectors", "r_previous_dilated_motion_vectors",
    "r_dilatedDepth", "r_internal_upscaled_color", "r_lock_status", "r_lock_input_luma", "r_prepared_input_color", "r_luma_history", "r_rcas_input", "r_imgMips",
    "r_upsample_maximum_bias_lut", "r_dilated_reactive_masks", "r_internal_temporal_reactive", "s_color"};

// Internal resources (Arm's fsr2Create, internalSurfaceDesc plus the Quality or Balanced / Performance extras); the pairs are ping-ponged by frame parity.
struct Textures {
    bgfx::TextureHandle prepared, recon_depth, dilated_mv[2], dilated_depth, lock_status[2], lock_input_luma, new_locks, upscaled[2], mips, luma_history[2],
        temporal_reactive[2], spd_atomic, dilated_reactive, max_bias, default_reactive, exposure_value, auto_exposure, output;
};

// The permutation the programs and textures were made for.
struct Variant {
    Preset preset = PRESET_QUALITY;
    bool hdr = false, inv = false;
    bool operator!=(const Variant& o) const { return preset != o.preset || hdr != o.hdr || inv != o.inv; }
};

struct Gpu {
    bgfx::ProgramHandle pass[P_COUNT];
    bgfx::ProgramHandle copy = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle srv[S_COUNT];
    bgfx::UniformHandle u_asr = BGFX_INVALID_HANDLE, u_pass = BGFX_INVALID_HANDLE, u_params = BGFX_INVALID_HANDLE;
    Textures t;
    Variant variant;
    int32_t rw = 0, rh = 0, ow = 0, oh = 0;   // sizes the textures were made for (0 = none)
    Gpu() {
        for (auto& p : pass) p = BGFX_INVALID_HANDLE;
        for (auto& s : srv) s = BGFX_INVALID_HANDLE;
        bgfx::TextureHandle* all = &t.prepared;
        for (size_t i = 0; i < sizeof(Textures) / sizeof(bgfx::TextureHandle); ++i) all[i] = BGFX_INVALID_HANDLE;
    }
};

void destroy_textures(Gpu& g) {
    bgfx::TextureHandle* all = &g.t.prepared;
    for (size_t i = 0; i < sizeof(Textures) / sizeof(bgfx::TextureHandle); ++i) {
        if (bgfx::isValid(all[i])) bgfx::destroy(all[i]);
        all[i] = BGFX_INVALID_HANDLE;
    }
    g.rw = g.rh = g.ow = g.oh = 0;
}

void destroy_gpu(Gpu& g) {
    destroy_textures(g);
    for (auto& p : g.pass)
        if (bgfx::isValid(p)) bgfx::destroy(p);
    if (bgfx::isValid(g.copy)) bgfx::destroy(g.copy);
    if (bgfx::isValid(g.vb)) bgfx::destroy(g.vb);
    for (auto& s : g.srv)
        if (bgfx::isValid(s)) bgfx::destroy(s);
    if (bgfx::isValid(g.u_asr)) bgfx::destroy(g.u_asr);
    if (bgfx::isValid(g.u_pass)) bgfx::destroy(g.u_pass);
    if (bgfx::isValid(g.u_params)) bgfx::destroy(g.u_params);
    g = Gpu();
}

#endif  // NUE_HAS_GFX

struct Impl {
    nue_gfx gfx = nullptr;
    nue_upscale_desc desc{};
    int32_t render_w = 1, render_h = 1;
    uint32_t frames = 0;
    // Arm ASR state across frames (ffxm_fsr2.cpp context)
    bool first = true;
    uint32_t resource_frame = 0;   // parity of the ping-pong resources
    int32_t frame_index = 0;
    float jitter_phase_count = 0.0f;
    float pre_exposure = 1.0f;
#if defined(NUE_HAS_GFX)
    Gpu gpu;
    uint32_t generation = 0;
    bool has_gpu = false;
#endif
};

#if defined(NUE_HAS_GFX)

struct Grave {
    nue_gfx gfx;
    uint32_t generation;
    Gpu gpu;
};
std::mutex g_mutex;
std::vector<Grave> g_graveyard;
std::vector<Impl*> g_impls;
std::set<nue_gfx> g_watched;
std::map<nue_gfx, std::thread::id> g_render_thread;

bool live_gpu(nue_gfx gfx, nue_gfx_native* n) {
    std::memset(n, 0, sizeof(*n));
    n->struct_size = sizeof(*n);
    if (!gfx || NUE_FAILED(nue_gfx_get_native(gfx, n))) return false;
    return n->bgfx_initialized && renderer_in(n->renderer, kAsrRenderers);
}

void flush_graveyard(nue_gfx gfx, uint32_t generation) {
    std::vector<Grave> mine;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (size_t i = 0; i < g_graveyard.size();) {
            if (g_graveyard[i].gfx == gfx) {
                mine.push_back(g_graveyard[i]);
                g_graveyard.erase(g_graveyard.begin() + long(i));
            } else {
                ++i;
            }
        }
    }
    for (Grave& g : mine)
        if (g.generation == generation) destroy_gpu(g.gpu);
}

// As fsr2.cpp: bgfx is only called on the thread that dispatched for this context; elsewhere the handles are dropped (bgfx frees them at shutdown).
void NUE_CALL on_gfx_event(void*, nue_gfx gfx, nue_gfx_notification what, int32_t, int32_t) {
    if (what != NUE_GFX_NOTIFY_DESTROYING) return;
    nue_gfx_native n;
    std::memset(&n, 0, sizeof(n));
    n.struct_size = sizeof(n);
    bool alive = NUE_SUCCEEDED(nue_gfx_get_native(gfx, &n)) && n.bgfx_initialized;
    std::vector<Gpu> doomed;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const auto rt = g_render_thread.find(gfx);
        alive = alive && rt != g_render_thread.end() && rt->second == std::this_thread::get_id();
        if (rt != g_render_thread.end()) g_render_thread.erase(rt);
        for (Impl* im : g_impls)
            if (im->gfx == gfx && im->has_gpu) {
                if (alive && im->generation == n.generation) doomed.push_back(im->gpu);
                im->gpu = Gpu();
                im->has_gpu = false;
            }
        for (size_t i = 0; i < g_graveyard.size();) {
            if (g_graveyard[i].gfx == gfx) {
                if (alive && g_graveyard[i].generation == n.generation) doomed.push_back(g_graveyard[i].gpu);
                g_graveyard.erase(g_graveyard.begin() + long(i));
            } else {
                ++i;
            }
        }
        g_watched.erase(gfx);
    }
    for (Gpu& g : doomed) destroy_gpu(g);
}

struct Vertex {
    float x, y, z, u, v;
};

bool create_programs(Gpu& g, const Variant& v) {
    g.variant = v;
    for (int i = 0; i < P_COUNT; ++i) {
        bgfx::ShaderHandle cs = make_shader(pass_blobs(i, v.preset, v.hdr, v.inv));
        if (!bgfx::isValid(cs)) return false;
        g.pass[i] = bgfx::createProgram(cs, true);
        if (!bgfx::isValid(g.pass[i])) return false;
    }
    bgfx::ShaderHandle vs = make_shader(kCopyVs), fs = make_shader(kCopyFs);
    if (!bgfx::isValid(vs) || !bgfx::isValid(fs)) {
        if (bgfx::isValid(vs)) bgfx::destroy(vs);
        if (bgfx::isValid(fs)) bgfx::destroy(fs);
        return false;
    }
    g.copy = bgfx::createProgram(vs, fs, true);
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    const bool bottom_left = bgfx::getCaps()->originBottomLeft;
    auto tv = [&](float clip_y) { return bottom_left ? clip_y * 0.5f + 0.5f : 0.5f - clip_y * 0.5f; };
    const Vertex tri[3] = {{-1.0f, -1.0f, 0.0f, 0.0f, tv(-1.0f)}, {3.0f, -1.0f, 0.0f, 2.0f, tv(-1.0f)}, {-1.0f, 3.0f, 0.0f, 0.0f, tv(3.0f)}};
    g.vb = bgfx::createVertexBuffer(bgfx::copy(tri, sizeof(tri)), layout);
    for (int i = 0; i < S_COUNT; ++i) g.srv[i] = bgfx::createUniform(kSrvNames[i], bgfx::UniformType::Sampler);
    g.u_asr = bgfx::createUniform("u_asr", bgfx::UniformType::Vec4, 8);
    g.u_pass = bgfx::createUniform("u_asr_pass", bgfx::UniformType::Vec4, 2);
    g.u_params = bgfx::createUniform("u_params", bgfx::UniformType::Vec4, 3);
    return bgfx::isValid(g.copy) && bgfx::isValid(g.vb);
}

// A texture usable as UAV and SRV, filled with zeros (Arm clears its resources before the first frame), or with a 32-bit value.
bgfx::TextureHandle make_uav(int32_t w, int32_t h, bgfx::TextureFormat::Enum fmt, uint32_t bytes_per_texel, bool mips = false, uint32_t fill32 = 0) {
    const uint64_t flags = BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    if (mips) return bgfx::createTexture2D(uint16_t(w), uint16_t(h), true, 1, fmt, flags);   // cleared on the first dispatch (reset)
    const bgfx::Memory* m = bgfx::alloc(uint32_t(w) * uint32_t(h) * bytes_per_texel);
    std::memset(m->data, 0, m->size);
    if (fill32 != 0 && bytes_per_texel == 4)
        for (uint32_t i = 0; i < m->size / 4u; ++i) std::memcpy(m->data + i * 4u, &fill32, 4);
    return bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, fmt, flags, m);
}

bgfx::TextureHandle make_const(int32_t w, int32_t h, bgfx::TextureFormat::Enum fmt, const void* data, uint32_t size, bool dynamic = false) {
    const uint64_t flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    if (dynamic) {
        bgfx::TextureHandle t = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, fmt, flags);
        bgfx::updateTexture2D(t, 0, 0, 0, 0, uint16_t(w), uint16_t(h), bgfx::copy(data, size));
        return t;
    }
    return bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, fmt, flags, bgfx::copy(data, size));
}

// Storage-image formats: read and write where a pass reads the image (atomics, new locks, the SPD mips and exposure), write for Arm's render targets.
bool formats_supported(Preset preset) {
    const bgfx::Caps* c = bgfx::getCaps();
    const uint32_t rw = BGFX_CAPS_FORMAT_TEXTURE_IMAGE_READ | BGFX_CAPS_FORMAT_TEXTURE_IMAGE_WRITE, wo = BGFX_CAPS_FORMAT_TEXTURE_IMAGE_WRITE;
    const std::pair<bgfx::TextureFormat::Enum, uint32_t> need[] = {
        {bgfx::TextureFormat::R32U, rw},     {bgfx::TextureFormat::R8, rw},       {bgfx::TextureFormat::R16F, rw},
        {bgfx::TextureFormat::RG16F, rw},    {bgfx::TextureFormat::R32F, wo},     {bgfx::TextureFormat::RG8, wo},
        {bgfx::TextureFormat::RGBA16F, wo},  {bgfx::TextureFormat::RGBA8, wo},
        {preset == PRESET_QUALITY ? bgfx::TextureFormat::RGBA16F : bgfx::TextureFormat::RG11B10F, wo},
        {preset == PRESET_QUALITY ? bgfx::TextureFormat::RGBA8 : bgfx::TextureFormat::R8S, wo}};
    for (const auto& f : need)
        if ((c->formats[f.first] & f.second) != f.second) return false;
    return (c->supported & BGFX_CAPS_COMPUTE) != 0;
}

void create_textures(Gpu& g, int32_t rw, int32_t rh, int32_t ow, int32_t oh) {
    Textures& t = g.t;
    const Preset preset = g.variant.preset;
    t.prepared = preset == PRESET_PERFORMANCE ? make_uav(rw, rh, bgfx::TextureFormat::RGBA8, 4) : make_uav(rw, rh, bgfx::TextureFormat::RGBA16F, 8);
    // the far depth as the lock pass stores it for the next frame (ffxm_fsr2_lock.h ClearResourcesForNextFrame): 1.0f, or 0 with inverted depth
    t.recon_depth = make_uav(rw, rh, bgfx::TextureFormat::R32U, 4, false, g.variant.inv ? 0u : 0x3f800000u);
    for (int i = 0; i < 2; ++i) {
        t.dilated_mv[i] = make_uav(rw, rh, bgfx::TextureFormat::RG16F, 4);
        t.lock_status[i] = make_uav(ow, oh, bgfx::TextureFormat::RG16F, 4);
        if (preset == PRESET_QUALITY) {
            t.upscaled[i] = make_uav(ow, oh, bgfx::TextureFormat::RGBA16F, 8);
            t.luma_history[i] = make_uav(ow, oh, bgfx::TextureFormat::RGBA8, 4);
        } else {
            t.upscaled[i] = make_uav(ow, oh, bgfx::TextureFormat::RG11B10F, 4);
            t.temporal_reactive[i] = make_uav(ow, oh, bgfx::TextureFormat::R8S, 1);
        }
    }
    t.dilated_depth = make_uav(rw, rh, bgfx::TextureFormat::R32F, 4);
    t.lock_input_luma = make_uav(rw, rh, bgfx::TextureFormat::R16F, 2);
    t.new_locks = make_uav(ow, oh, bgfx::TextureFormat::R8, 1);
    t.mips = make_uav(std::max(1, rw / 2), std::max(1, rh / 2), bgfx::TextureFormat::R16F, 2, true);
    t.spd_atomic = make_uav(1, 1, bgfx::TextureFormat::R32U, 4);
    t.dilated_reactive = make_uav(rw, rh, bgfx::TextureFormat::RG8, 2);
    t.auto_exposure = make_uav(1, 1, bgfx::TextureFormat::RG16F, 4);
    t.output = make_uav(ow, oh, bgfx::TextureFormat::RGBA16F, 8);
    int16_t bias[FFXM_FSR2_MAXIMUM_BIAS_TEXTURE_WIDTH * FFXM_FSR2_MAXIMUM_BIAS_TEXTURE_HEIGHT];
    for (int i = 0; i < FFXM_FSR2_MAXIMUM_BIAS_TEXTURE_WIDTH * FFXM_FSR2_MAXIMUM_BIAS_TEXTURE_HEIGHT; ++i)
        bias[i] = int16_t(std::lround(ffxmFsr2MaximumBias[i] / 2.0f * 32767.0f));
    t.max_bias = make_const(FFXM_FSR2_MAXIMUM_BIAS_TEXTURE_WIDTH, FFXM_FSR2_MAXIMUM_BIAS_TEXTURE_HEIGHT, bgfx::TextureFormat::R16S, bias, sizeof(bias));
    const uint8_t zero8 = 0;
    t.default_reactive = make_const(1, 1, bgfx::TextureFormat::R8, &zero8, 1);
    const float exposure[2] = {0.0f, 0.0f};
    t.exposure_value = make_const(1, 1, bgfx::TextureFormat::RG32F, exposure, sizeof(exposure), true);
    g.rw = rw;
    g.rh = rh;
    g.ow = ow;
    g.oh = oh;
}

template <typename T>
void clear_texture(bgfx::TextureHandle t, int32_t w, int32_t h, uint8_t mip, const T& value) {
    const bgfx::Memory* m = bgfx::alloc(uint32_t(w) * uint32_t(h) * uint32_t(sizeof(T)));
    T* p = reinterpret_cast<T*>(m->data);
    for (int32_t i = 0; i < w * h; ++i) p[i] = value;
    bgfx::updateTexture2D(t, 0, mip, 0, 0, uint16_t(w), uint16_t(h), m);
}

// Arm's samplers are point-clamp and linear-clamp; in bgfx each texture binding carries its own: point samples are texel reads in the callbacks, so every
// SRV is bound with linear clamp (texel reads and gathers ignore the filter).
const uint32_t kLinearClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
const uint32_t kPointClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;

#endif  // NUE_HAS_GFX

nue_result check_desc(const nue_upscale_desc* desc, int32_t rw, int32_t rh) {
    if (desc->flags & NUE_UPSCALE_LOW_RES_MOTION)   // upscale.h: this flag says the motion vectors are at the OUTPUT size
        return nuei::fail(NUE_ERR_UNSUPPORTED, "Arm ASR: motion vectors at the output size are not built");
    if (std::max(rw, rh) < 64) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "Arm ASR: the render size must be at least 64 pixels on its longest side");
    return NUE_OK;
}

nue_result asr_create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out) {
    const nue_result r = check_desc(desc, rw, rh);
    if (NUE_FAILED(r)) return r;
    auto* im = new Impl();
    im->gfx = gfx;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
#if defined(NUE_HAS_GFX)
    bool watch = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_impls.push_back(im);
        watch = g_watched.insert(gfx).second;
    }
    if (watch) nue_gfx_add_listener(gfx, on_gfx_event, nullptr);
#endif
    *out = im;
    return NUE_OK;
}

void asr_destroy(void* impl) {
    auto* im = static_cast<Impl*>(impl);
    if (!im) return;
#if defined(NUE_HAS_GFX)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_impls.erase(std::remove(g_impls.begin(), g_impls.end(), im), g_impls.end());
        if (im->has_gpu) g_graveyard.push_back({im->gfx, im->generation, im->gpu});
    }
#endif
    delete im;
}

nue_result asr_configure(void* impl, const nue_upscale_desc* desc, int32_t rw, int32_t rh) {
    auto* im = static_cast<Impl*>(impl);
    const nue_result r = check_desc(desc, rw, rh);
    if (NUE_FAILED(r)) return r;
    im->desc = *desc;   // a change of the preset, NUE_UPSCALE_HDR or INVERTED_DEPTH rebuilds the programs on the next dispatch
    im->render_w = rw;
    im->render_h = rh;
    im->first = true;   // the resources follow the new sizes on the next dispatch; history is gone
    return NUE_OK;
}

nue_result asr_dispatch(void* impl, const nue_upscale_inputs* in) {
    auto* im = static_cast<Impl*>(impl);
#if defined(NUE_HAS_GFX)
    nue_gfx_native n;
    if (!live_gpu(im->gfx, &n)) return NUE_OK_NOOP;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_render_thread[im->gfx] = std::this_thread::get_id();
    }
    flush_graveyard(im->gfx, n.generation);
    if (im->has_gpu && im->generation != n.generation) {
        im->gpu = Gpu();
        im->has_gpu = false;
    }
    const bool inverted = (im->desc.flags & NUE_UPSCALE_INVERTED_DEPTH) != 0;
    Variant variant;
    variant.preset = fp16_renderer(n.renderer) ? preset_for(im->desc) : PRESET_QUALITY;   // Vulkan / Metal: Arm's fp32 path, Quality only
    variant.hdr = (im->desc.flags & NUE_UPSCALE_HDR) != 0 || variant.preset == PRESET_PERFORMANCE;   // Performance: Arm's HDR path (top of this file)
    variant.inv = inverted;
    if (im->has_gpu && im->gpu.variant != variant) {   // configure() changed the permutation: new programs and resources (the history is reset anyway)
        destroy_gpu(im->gpu);
        im->has_gpu = false;
    }
    Gpu& g = im->gpu;
    if (!im->has_gpu) {
        if (!formats_supported(variant.preset))
            return nuei::fail(NUE_ERR_UNSUPPORTED, "Arm ASR: this renderer lacks compute or a storage-image format Arm ASR needs");
        if (!create_programs(g, variant)) {
            destroy_gpu(g);
            return nuei::fail(NUE_ERR_UNSUPPORTED, "Arm ASR: no compute shaders for this renderer");
        }
        im->generation = n.generation;
        im->has_gpu = true;
        im->first = true;
    }
    const int32_t rw = im->render_w, rh = im->render_h, ow = im->desc.output_width, oh = im->desc.output_height;
    if (g.rw != rw || g.rh != rh || g.ow != ow || g.oh != oh) {
        destroy_textures(g);
        create_textures(g, rw, rh, ow, oh);
        im->first = true;
    }
    Textures& t = g.t;
    const bool quality = g.variant.preset == PRESET_QUALITY;

    // ---- frame state (fsr2Dispatch)
    const bool reset = im->first || (in->flags & NUE_UPSCALE_RESET_HISTORY) != 0;
    im->first = false;
    const bool odd = (im->resource_frame & 1u) != 0;
    const int srv = odd ? 1 : 0, uav = odd ? 0 : 1;   // _1 / _2 of Arm: index 0 / 1
    const int cur_mv = odd ? 1 : 0, prev_mv = odd ? 0 : 1;
    if (reset) {
        im->frame_index = 0;
        clear_texture<uint32_t>(t.lock_status[srv], ow, oh, 0, 0u);
        if (quality) {
            clear_texture<uint64_t>(t.upscaled[srv], ow, oh, 0, 0ull);
        } else {
            clear_texture<uint32_t>(t.upscaled[srv], ow, oh, 0, 0u);
            clear_texture<uint8_t>(t.temporal_reactive[srv], ow, oh, 0, uint8_t(0));
        }
        int32_t mw = std::max(1, rw / 2), mh = std::max(1, rh / 2);
        for (uint8_t mip = 0;; ++mip) {
            clear_texture<uint16_t>(t.mips, mw, mh, mip, uint16_t(0));
            if (mw == 1 && mh == 1) break;
            mw = std::max(1, mw / 2);
            mh = std::max(1, mh / 2);
        }
        clear_texture<uint32_t>(t.auto_exposure, 1, 1, 0, 0x7C00BC00u);   // RG16F (-1, 1e8): 1e8 is +inf in half, as Arm's clear of its RG16F texture gives
    } else {
        ++im->frame_index;
    }
    const int32_t phase = int32_t(8.0f * std::pow(float(ow) / float(rw), 2.0f));   // ffxmFsr2GetJitterPhaseCount
    if (reset || im->jitter_phase_count == 0.0f) {
        im->jitter_phase_count = float(phase);
    } else if (float(phase) > im->jitter_phase_count) {
        im->jitter_phase_count += 1.0f;
    } else if (float(phase) < im->jitter_phase_count) {
        im->jitter_phase_count -= 1.0f;
    }

    // exposure: the app's texture, the auto exposure, or a 1x1 with exposure_value (0 = 1.0 in the shaders)
    const bool auto_exposure = (im->desc.flags & NUE_UPSCALE_AUTO_EXPOSURE) != 0;
    bgfx::TextureHandle exposure = t.exposure_value;
    if (auto_exposure) {
        exposure = t.auto_exposure;
    } else if (in->exposure != NUE_UPSCALE_NO_TEXTURE) {
        exposure = {uint16_t(in->exposure)};
    } else {
        const float e[2] = {in->exposure_value, 0.0f};
        bgfx::updateTexture2D(t.exposure_value, 0, 0, 0, 0, 1, 1, bgfx::copy(e, sizeof(e)));
    }
    const bgfx::TextureHandle color = {uint16_t(in->color)}, depth = {uint16_t(in->depth)}, motion = {uint16_t(in->motion)};
    const bgfx::TextureHandle reactive = in->reactive != NUE_UPSCALE_NO_TEXTURE ? bgfx::TextureHandle{uint16_t(in->reactive)} : t.default_reactive;

    // ---- constants (cbFSR2; ffxm_fsr2_callbacks_bgfx.h reads them in this order)
    const float near_z = in->near_z > 0.0f ? in->near_z : 0.1f, far_z = in->far_z > 0.0f ? in->far_z : 1000.0f;
    const float fov_y = in->fov_y_radians > 0.0f ? in->fov_y_radians : 1.0f;
    const bool infinite = (im->desc.flags & NUE_UPSCALE_INFINITE_FAR) != 0;
    float fmin = std::min(near_z, far_z), fmax = std::max(near_z, far_z);   // setupDeviceDepthToViewSpaceDepthParams: the order of near / far does not matter
    if (inverted) std::swap(fmin, fmax);
    const float q = fmax / (fmin - fmax);
    // infinite far (upscale.h: far_z ignored): Arm's terms with the near plane, -near - eps (standard) or near (inverted)
    const float elem_c = infinite ? (inverted ? 1.1920929e-07f : (-1.0f - 1.1920929e-07f)) : q;
    const float elem_e = infinite ? (inverted ? near_z : (-near_z - 1.1920929e-07f)) : q * fmin;
    const float aspect = float(rw) / float(rh);
    const float cot_half_fov = std::cos(0.5f * fov_y) / std::sin(0.5f * fov_y);
    const float prev_pre_exposure = im->pre_exposure;
    im->pre_exposure = 1.0f;
    const float tan_half_fov_x = std::tan(fov_y * 0.5f) * aspect;
    const float cb[32] = {
        float(rw), float(rh), float(rw), float(rh),                                        // renderSize, maxRenderSize
        float(ow), float(oh), float(in->color_width > 0 ? in->color_width : rw), float(in->color_height > 0 ? in->color_height : rh),
        float(std::max(1, rw / 32)), float(std::max(1, rh / 32)), 4.0f, float(im->frame_index),   // luma mip dimensions (render size / (2 << 4)), level, frame
        -elem_c, elem_e, 1.0f / (cot_half_fov / aspect), 1.0f / cot_half_fov,              // deviceToViewDepth
        in->jitter_x, in->jitter_y, -1.0f / float(rw), -1.0f / float(rh),                   // jitter; motion vectors are current - previous in pixels
        float(rw) / float(ow), float(rh) / float(oh), 0.0f, 0.0f,                           // downscale factor, jitter cancellation
        im->pre_exposure, prev_pre_exposure, tan_half_fov_x, im->jitter_phase_count,
        std::max(0.0f, std::min(1.0f, in->delta_time_ms / 1000.0f)), 0.0f, 1.0f, 0.0f};
    bgfx::setUniform(g.u_asr, cb, 8);   // uniforms set outside a draw persist for the following dispatches of this frame

    // ---- luminance pyramid (SPD over the render size: ffxSpdSetup with rect 0,0,rw,rh)
    const uint32_t groups_x = (uint32_t(rw) - 1u) / 64u + 1u, groups_y = (uint32_t(rh) - 1u) / 64u + 1u;
    const uint32_t spd_mips = uint32_t(std::min(std::floor(std::log2(float(std::max(rw, rh)))), 12.0f));
    {
        const float spd[8] = {float(spd_mips), float(groups_x * groups_y), 0.0f, 0.0f, float(rw), float(rh), 0.0f, 0.0f};
        bgfx::setUniform(g.u_pass, spd, 2);
        bgfx::setTexture(0, g.srv[S_COLOR], color, kLinearClamp);
        bgfx::setImage(1, t.spd_atomic, 0, bgfx::Access::ReadWrite);
        bgfx::setImage(2, t.mips, 4, bgfx::Access::ReadWrite);   // FFXM_FSR2_SHADING_CHANGE_MIP_LEVEL
        bgfx::setImage(3, t.mips, 5, bgfx::Access::ReadWrite);
        bgfx::setImage(4, t.auto_exposure, 0, bgfx::Access::ReadWrite);
        bgfx::dispatch(bgfx::ViewId(kViewFirst + 0), g.pass[P_LUMINANCE], groups_x, groups_y, 1);
    }
    // Arm's fragment passes: one thread per pixel of their viewport (8x8 groups)
    const uint32_t src_x = uint32_t(rw + 7) / 8u, src_y = uint32_t(rh + 7) / 8u, dst_x = uint32_t(ow + 7) / 8u, dst_y = uint32_t(oh + 7) / 8u;
    // ---- reconstruct previous depth, dilate (render targets: dilated depth, dilated motion vectors, lock luma)
    bgfx::setUniform(g.u_asr, cb, 8);
    bgfx::setTexture(0, g.srv[S_MOTION], motion, kLinearClamp);
    bgfx::setTexture(1, g.srv[S_DEPTH], depth, kLinearClamp);
    bgfx::setTexture(2, g.srv[S_COLOR], color, kLinearClamp);
    bgfx::setTexture(3, g.srv[S_EXPOSURE], exposure, kPointClamp);
    bgfx::setImage(4, t.recon_depth, 0, bgfx::Access::ReadWrite);
    bgfx::setImage(5, t.dilated_depth, 0, bgfx::Access::Write);
    bgfx::setImage(6, t.dilated_mv[cur_mv], 0, bgfx::Access::Write);
    bgfx::setImage(7, t.lock_input_luma, 0, bgfx::Access::Write);
    bgfx::dispatch(bgfx::ViewId(kViewFirst + 1), g.pass[P_RECONSTRUCT], src_x, src_y, 1);
    // ---- depth clip (render targets: dilated reactive masks, prepared colour)
    bgfx::setUniform(g.u_asr, cb, 8);
    bgfx::setTexture(0, g.srv[S_RECON_DEPTH], t.recon_depth, kPointClamp);
    bgfx::setTexture(1, g.srv[S_DILATED_MV], t.dilated_mv[cur_mv], kLinearClamp);
    bgfx::setTexture(2, g.srv[S_DILATED_DEPTH], t.dilated_depth, kLinearClamp);
    bgfx::setTexture(3, g.srv[S_REACTIVE], reactive, kLinearClamp);
    bgfx::setTexture(4, g.srv[S_TC], t.default_reactive, kLinearClamp);
    bgfx::setTexture(5, g.srv[S_PREV_DILATED_MV], t.dilated_mv[prev_mv], kLinearClamp);
    bgfx::setTexture(6, g.srv[S_MOTION], motion, kLinearClamp);
    bgfx::setTexture(7, g.srv[S_COLOR], color, kLinearClamp);
    bgfx::setTexture(8, g.srv[S_DEPTH], depth, kLinearClamp);
    bgfx::setTexture(9, g.srv[S_EXPOSURE], exposure, kPointClamp);
    bgfx::setImage(10, t.dilated_reactive, 0, bgfx::Access::Write);
    bgfx::setImage(11, t.prepared, 0, bgfx::Access::Write);
    bgfx::dispatch(bgfx::ViewId(kViewFirst + 2), g.pass[P_DEPTH_CLIP], src_x, src_y, 1);
    // ---- lock (compute in Arm's too)
    bgfx::setUniform(g.u_asr, cb, 8);
    bgfx::setTexture(0, g.srv[S_LOCK_INPUT_LUMA], t.lock_input_luma, kLinearClamp);
    bgfx::setImage(1, t.new_locks, 0, bgfx::Access::ReadWrite);
    bgfx::setImage(2, t.recon_depth, 0, bgfx::Access::ReadWrite);
    bgfx::dispatch(bgfx::ViewId(kViewFirst + 3), g.pass[P_LOCK], src_x, src_y, 1);
    // ---- accumulate (render targets: upscaled colour, luma history or temporal reactive, lock status, output unless RCAS follows)
    const bool sharpen = im->desc.sharpness > 0.0f;
    {
        const float acc[8] = {sharpen ? 1.0f : 0.0f, 0, 0, 0, 0, 0, 0, 0};
        bgfx::setUniform(g.u_asr, cb, 8);
        bgfx::setUniform(g.u_pass, acc, 2);
        bgfx::setTexture(0, g.srv[S_EXPOSURE], exposure, kPointClamp);
        bgfx::setTexture(1, g.srv[S_DILATED_REACTIVE], t.dilated_reactive, kLinearClamp);
        bgfx::setTexture(2, g.srv[S_DILATED_MV], t.dilated_mv[cur_mv], kLinearClamp);
        bgfx::setTexture(3, g.srv[S_UPSCALED], t.upscaled[srv], kLinearClamp);
        bgfx::setTexture(4, g.srv[S_LOCK_STATUS], t.lock_status[srv], kLinearClamp);
        bgfx::setTexture(5, g.srv[S_PREPARED], t.prepared, kLinearClamp);
        bgfx::setTexture(6, g.srv[S_MAX_BIAS], t.max_bias, kLinearClamp);
        bgfx::setTexture(7, g.srv[S_MIPS], t.mips, kLinearClamp);
        bgfx::setTexture(8, g.srv[S_AUTO_EXPOSURE], t.auto_exposure, kPointClamp);
        if (quality) {
            bgfx::setTexture(9, g.srv[S_LUMA_HISTORY], t.luma_history[srv], kLinearClamp);
        } else {
            bgfx::setTexture(9, g.srv[S_TEMPORAL_REACTIVE], t.temporal_reactive[srv], kLinearClamp);
            bgfx::setTexture(15, g.srv[S_LUMA_HISTORY], t.default_reactive, kLinearClamp);   // declared by Arm's code, never read with these presets
        }
        bgfx::setImage(10, t.new_locks, 0, bgfx::Access::ReadWrite);
        bgfx::setImage(11, t.upscaled[uav], 0, bgfx::Access::Write);
        bgfx::setImage(12, quality ? t.luma_history[uav] : t.temporal_reactive[uav], 0, bgfx::Access::Write);
        bgfx::setImage(13, t.lock_status[uav], 0, bgfx::Access::Write);
        bgfx::setImage(14, t.output, 0, bgfx::Access::Write);
        bgfx::dispatch(bgfx::ViewId(kViewFirst + 4), g.pass[P_ACCUMULATE], dst_x, dst_y, 1);
    }
    if (sharpen) {
        const float s = std::min(std::max(im->desc.sharpness, 0.0f), 1.0f);
        const float rcas[8] = {std::exp2(-((-2.0f * s) + 2.0f)), 0, 0, 0, 0, 0, 0, 0};   // FsrRcasCon(con, 2 - 2 * sharpness): exp2(-stops)
        bgfx::setUniform(g.u_asr, cb, 8);
        bgfx::setUniform(g.u_pass, rcas, 2);
        bgfx::setTexture(0, g.srv[S_EXPOSURE], exposure, kPointClamp);
        bgfx::setTexture(1, g.srv[S_RCAS_INPUT], t.upscaled[uav], kPointClamp);
        bgfx::setImage(2, t.output, 0, bgfx::Access::Write);
        bgfx::dispatch(bgfx::ViewId(kViewFirst + 5), g.pass[P_RCAS], dst_x, dst_y, 1);
    }
    im->resource_frame = (im->resource_frame + 1u) % 2u;

    // ---- copy Arm ASR's output to the caller's target at output_x / output_y (1:1, point sampled)
    bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
    if (in->output != NUE_UPSCALE_OUTPUT_BACKBUFFER) {
        const bgfx::TextureHandle ot = {uint16_t(in->output)};
        target = bgfx::createFrameBuffer(1, &ot, false);
        if (!bgfx::isValid(target)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: output texture %u is not a render target", in->output);
    }
    const bgfx::ViewId copy_view = bgfx::ViewId(kViewFirst + 6);
    bgfx::setViewName(copy_view, "nue arm asr copy");
    bgfx::setViewRect(copy_view, uint16_t(in->output_x), uint16_t(in->output_y), uint16_t(ow), uint16_t(oh));
    bgfx::setViewFrameBuffer(copy_view, target);
    bgfx::setViewClear(copy_view, BGFX_CLEAR_NONE);
    bgfx::setViewTransform(copy_view, nullptr, nullptr);
    const float params[12] = {float(ow), float(oh), 1.0f / float(ow), 1.0f / float(oh), float(ow), float(oh), 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    bgfx::setUniform(g.u_params, params, 3);
    bgfx::setTexture(0, g.srv[S_COPY], t.output, kPointClamp);
    bgfx::setVertexBuffer(0, g.vb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::submit(copy_view, g.copy);
    if (bgfx::isValid(target)) bgfx::destroy(target);
    ++im->frames;
    return NUE_OK;
#else
    (void)im;
    (void)in;
    return NUE_ERR_UNSUPPORTED;
#endif
}

nue_result asr_stats(void* impl, nue_upscale_stats* out) {
    out->frames_rendered = static_cast<Impl*>(impl)->frames;
    return NUE_OK;
}

}  // namespace

extern const nue_upscaler_ops kArmAsr;
const nue_upscaler_ops kArmAsr = {sizeof(nue_upscaler_ops), NUE_UPSCALER_ARM_ASR, "Arm ASR", asr_probe, asr_create, asr_destroy, asr_configure,
                                  asr_dispatch, asr_stats, nullptr};

}  // namespace nueup
