// METALFX_SPATIAL and METALFX_TEMPORAL: Apple's MetalFX (MTLFXSpatialScaler, MTLFXTemporalScaler) on the Metal renderer, macOS 13 / iOS 16 and later. MetalFX
// is a system framework: nothing of Apple's is in this repository; libnue weak-links MetalFX.framework (src/upscale/CMakeLists.txt), so it still loads on
// older systems, where the probe says why it is unavailable.
//
// Both encode into bgfx's MTLCommandBuffer inside a gfx native pass (after view 240, when bgfx's encoders of the earlier views have ended): the gfx module
// gives the id<MTLTexture> of each bgfx texture with its MTLTextureUsage, and the command buffer (include/nue/gfx.h, API 0.1.9; Metal side: origin/gfx
// 9ca0200, compiled by gfx's ios-arm64-gfx CI job, never run). Every texture's usage is checked against what the scaler asks for. The scaler
// is created inside the first pass, with the pixel formats of the real textures, and recreated when sizes or formats change. Its output is this provider's
// texture (render target + shader write, private storage: what MetalFX asks for); view 241 copies it into the caller's target at output_x / output_y.
//   * Spatial: colour only; colour processing "perceptual" for SDR, "HDR" with NUE_UPSCALE_HDR.
//   * Temporal: colour, depth, motion (NUE: render pixels, current minus previous; motionVectorScale (-1, -1) so MetalFX gets them pointing to the previous
//     frame), jitter in render pixels as nue_upscale_get_jitter gives it, depthReversed from NUE_UPSCALE_INVERTED_DEPTH, auto exposure from
//     NUE_UPSCALE_AUTO_EXPOSURE, reset, inputContentWidth / Height = the render size of the frame.
// NEVER COMPILED OR RUN HERE: written on Windows; compiled only by an Apple CI build with the graphics module, run only on a Mac or an iPhone. Unverified: the
// jitter and motion-vector signs, and that bgfx's Metal textures carry the usage / storage MetalFX checks.
#if defined(__APPLE__)
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>

#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "../probe_util.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>

#if defined(NUE_HAS_GFX)
#include <bgfx/bgfx.h>

#include "../shaders/generated/vs_upscale.bin.h"
#include "../shaders/generated/fs_bilinear.bin.h"
#endif

namespace nueup {

extern const uint32_t kTemporalCaps;   // vendor_runtime.cpp

namespace {

#if defined(NUE_HAS_GFX)
// MetalFX on this system and GPU: the classes exist (macOS 13 / iOS 16, weak-linked) and the system device supports the scaler.
bool metalfx_supported(bool temporal, char* why, size_t why_size) {
    if (@available(macOS 13.0, iOS 16.0, *)) {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device) {
            std::snprintf(why, why_size, "no Metal device");
            return false;
        }
        const BOOL ok = temporal ? [MTLFXTemporalScalerDescriptor supportsDevice:device] : [MTLFXSpatialScalerDescriptor supportsDevice:device];
        if (!ok) std::snprintf(why, why_size, "MetalFX %s scaling is not supported on this GPU", temporal ? "temporal" : "spatial");
        return ok;
    }
    std::snprintf(why, why_size, "MetalFX needs macOS 13 / iOS 16 or later");
    return false;
}
#endif

struct Scaler {
    bool failed = false;
    char why[96] = "";
    id spatial = nil;    // id<MTLFXSpatialScaler>
    id temporal = nil;   // id<MTLFXTemporalScaler>
    uint32_t color_format = 0, depth_format = 0, motion_format = 0, output_format = 0;
    int32_t rw = 0, rh = 0, ow = 0, oh = 0;
};

struct PassData {
    std::shared_ptr<Scaler> scaler;
    bool is_temporal = false;
    uint32_t flags = 0;   // nue_upscale_desc.flags
    uint32_t color = 0, depth = 0, motion = 0, output = 0;
    int32_t rw = 0, rh = 0, ow = 0, oh = 0;
    float jx = 0.0f, jy = 0.0f;
    bool reset = false;
};

#if defined(NUE_HAS_GFX)

bool native_texture(nue_gfx gfx, uint32_t texture, nue_gfx_native_texture* out) {
    std::memset(out, 0, sizeof(*out));
    out->struct_size = sizeof(*out);
    return NUE_SUCCEEDED(nue_gfx_get_native_texture(gfx, texture, out)) && out->resource != 0;
}

id<MTLTexture> mtl_texture(const nue_gfx_native_texture& t) { return (__bridge id<MTLTexture>)(void*)(uintptr_t)t.resource; }

void NUE_CALL native_pass(void* userdata, nue_gfx gfx, const nue_gfx_native_pass* pass) {
    std::unique_ptr<PassData> pd(static_cast<PassData*>(userdata));
    Scaler& s = *pd->scaler;
    if (s.failed || pass->renderer != NUE_RENDERER_METAL) return;
    if (@available(macOS 13.0, iOS 16.0, *)) {
        id<MTLDevice> device = (__bridge id<MTLDevice>)(void*)(uintptr_t)pass->device;
        id<MTLCommandBuffer> cb = (__bridge id<MTLCommandBuffer>)(void*)(uintptr_t)pass->command_list;
        nue_gfx_native_texture color, depth, motion, output;
        if (!native_texture(gfx, pd->color, &color) || !native_texture(gfx, pd->output, &output) ||
            (pd->is_temporal && (!native_texture(gfx, pd->depth, &depth) || !native_texture(gfx, pd->motion, &motion)))) {
            s.failed = true;
            std::snprintf(s.why, sizeof(s.why), "no id<MTLTexture> for a bgfx texture (gfx Metal native access)");
            return;
        }
        const bool changed = s.rw != pd->rw || s.rh != pd->rh || s.ow != pd->ow || s.oh != pd->oh || s.color_format != color.native_format ||
                             s.output_format != output.native_format ||
                             (pd->is_temporal && (s.depth_format != depth.native_format || s.motion_format != motion.native_format));
        if (changed) {
            s.spatial = nil;
            s.temporal = nil;
        }
        if (!pd->is_temporal && !s.spatial) {
            MTLFXSpatialScalerDescriptor* d = [[MTLFXSpatialScalerDescriptor alloc] init];
            d.inputWidth = NSUInteger(pd->rw);
            d.inputHeight = NSUInteger(pd->rh);
            d.outputWidth = NSUInteger(pd->ow);
            d.outputHeight = NSUInteger(pd->oh);
            d.colorTextureFormat = MTLPixelFormat(color.native_format);
            d.outputTextureFormat = MTLPixelFormat(output.native_format);
            d.colorProcessingMode = (pd->flags & NUE_UPSCALE_HDR) ? MTLFXSpatialScalerColorProcessingModeHDR : MTLFXSpatialScalerColorProcessingModePerceptual;
            s.spatial = [d newSpatialScalerWithDevice:device];
            if (!s.spatial) {
                s.failed = true;
                std::snprintf(s.why, sizeof(s.why), "MetalFX could not create the spatial scaler (%dx%d -> %dx%d)", pd->rw, pd->rh, pd->ow, pd->oh);
                return;
            }
        }
        if (pd->is_temporal && !s.temporal) {
            MTLFXTemporalScalerDescriptor* d = [[MTLFXTemporalScalerDescriptor alloc] init];
            d.inputWidth = NSUInteger(pd->rw);
            d.inputHeight = NSUInteger(pd->rh);
            d.outputWidth = NSUInteger(pd->ow);
            d.outputHeight = NSUInteger(pd->oh);
            d.colorTextureFormat = MTLPixelFormat(color.native_format);
            d.depthTextureFormat = MTLPixelFormat(depth.native_format);
            d.motionTextureFormat = MTLPixelFormat(motion.native_format);
            d.outputTextureFormat = MTLPixelFormat(output.native_format);
            d.autoExposureEnabled = (pd->flags & NUE_UPSCALE_AUTO_EXPOSURE) != 0;
            s.temporal = [d newTemporalScalerWithDevice:device];
            if (!s.temporal) {
                s.failed = true;
                std::snprintf(s.why, sizeof(s.why), "MetalFX could not create the temporal scaler (%dx%d -> %dx%d)", pd->rw, pd->rh, pd->ow, pd->oh);
                return;
            }
            pd->reset = true;
        }
        s.rw = pd->rw;
        s.rh = pd->rh;
        s.ow = pd->ow;
        s.oh = pd->oh;
        s.color_format = color.native_format;
        s.output_format = output.native_format;
        if (pd->is_temporal) {
            s.depth_format = depth.native_format;
            s.motion_format = motion.native_format;
        }
        // the gfx module reports a Metal texture's MTLTextureUsage in `state`: each texture must carry what the scaler asks for
        auto usage_ok = [&](const nue_gfx_native_texture& t, MTLTextureUsage need, const char* what) {
            if ((MTLTextureUsage(t.state) & need) == need) return true;
            s.failed = true;
            std::snprintf(s.why, sizeof(s.why), "MetalFX needs usage 0x%lx on the %s texture (bgfx gave 0x%x)", (unsigned long)need, what, t.state);
            return false;
        };
        if (!pd->is_temporal) {
            id<MTLFXSpatialScaler> sc = s.spatial;
            if (!usage_ok(color, sc.colorTextureUsage, "colour") || !usage_ok(output, sc.outputTextureUsage, "output")) return;
            sc.colorTexture = mtl_texture(color);
            sc.outputTexture = mtl_texture(output);
            sc.inputContentWidth = NSUInteger(pd->rw);
            sc.inputContentHeight = NSUInteger(pd->rh);
            [sc encodeToCommandBuffer:cb];
        } else {
            id<MTLFXTemporalScaler> sc = s.temporal;
            if (!usage_ok(color, sc.colorTextureUsage, "colour") || !usage_ok(depth, sc.depthTextureUsage, "depth") ||
                !usage_ok(motion, sc.motionTextureUsage, "motion") || !usage_ok(output, sc.outputTextureUsage, "output"))
                return;
            sc.colorTexture = mtl_texture(color);
            sc.depthTexture = mtl_texture(depth);
            sc.motionTexture = mtl_texture(motion);
            sc.outputTexture = mtl_texture(output);
            sc.inputContentWidth = NSUInteger(pd->rw);
            sc.inputContentHeight = NSUInteger(pd->rh);
            sc.jitterOffsetX = pd->jx;
            sc.jitterOffsetY = pd->jy;
            sc.motionVectorScaleX = -1.0f;
            sc.motionVectorScaleY = -1.0f;
            sc.depthReversed = (pd->flags & NUE_UPSCALE_INVERTED_DEPTH) != 0;
            sc.reset = pd->reset;
            [sc encodeToCommandBuffer:cb];
        }
    }
}

constexpr bgfx::ViewId kViewPass = 240, kViewCopy = 241;
const uint32_t kPointClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;

struct Gpu {
    bgfx::ProgramHandle copy = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle s_color = BGFX_INVALID_HANDLE, u_params = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle out = BGFX_INVALID_HANDLE;   // output size, RGBA16F, render target + shader write: MetalFX writes it
    int32_t ow = 0, oh = 0;
    uint32_t generation = 0;
    bool ready = false;
};

struct Vertex {
    float x, y, z, u, v;
};

bool create_gpu(Gpu& g) {
    g.copy = bgfx::createProgram(bgfx::createShader(bgfx::makeRef(vs_upscale_mtl, sizeof(vs_upscale_mtl))),
                                 bgfx::createShader(bgfx::makeRef(fs_bilinear_mtl, sizeof(fs_bilinear_mtl))), true);
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    const bool bottom_left = bgfx::getCaps()->originBottomLeft;
    auto tv = [&](float clip_y) { return bottom_left ? clip_y * 0.5f + 0.5f : 0.5f - clip_y * 0.5f; };
    const Vertex tri[3] = {{-1.0f, -1.0f, 0.0f, 0.0f, tv(-1.0f)}, {3.0f, -1.0f, 0.0f, 2.0f, tv(-1.0f)}, {-1.0f, 3.0f, 0.0f, 0.0f, tv(3.0f)}};
    g.vb = bgfx::createVertexBuffer(bgfx::copy(tri, sizeof(tri)), layout);
    g.s_color = bgfx::createUniform("s_color", bgfx::UniformType::Sampler);
    g.u_params = bgfx::createUniform("u_params", bgfx::UniformType::Vec4, 3);
    return bgfx::isValid(g.copy) && bgfx::isValid(g.vb);
}

#endif  // NUE_HAS_GFX

struct Impl {
    nue_gfx gfx = nullptr;
    nue_upscale_desc desc{};
    bool temporal = false;
    int32_t render_w = 1, render_h = 1;
    uint32_t frames = 0;
    bool reset_next = true;
    std::shared_ptr<Scaler> scaler = std::make_shared<Scaler>();
#if defined(NUE_HAS_GFX)
    Gpu gpu;
#endif
};

void probe(nue_gfx gfx, nue_upscaler_info* info, bool temporal) {
    info->caps = temporal ? ((kTemporalCaps & ~(NUE_UPSCALE_CAP_REACTIVE_MASK | NUE_UPSCALE_CAP_NEEDS_EXPOSURE)) | NUE_UPSCALE_CAP_ML)
                          : (NUE_UPSCALE_CAP_SPATIAL | NUE_UPSCALE_CAP_HDR);
    info->renderers = 1u << NUE_RENDERER_METAL;
    info->max_framegen = NUE_FRAMEGEN_OFF;
    info->available = NUE_FALSE;
#if defined(NUE_HAS_GFX)
    const DeviceFacts f = device_facts(gfx);
    if (!f.live) {
        std::snprintf(info->reason, sizeof(info->reason), "needs a live Metal renderer");
        return;
    }
    if (reason_wrong_renderer(f, 1u << NUE_RENDERER_METAL, "Metal", info)) return;
    char why[96] = "";
    if (!metalfx_supported(temporal, why, sizeof(why))) {
        std::snprintf(info->reason, sizeof(info->reason), "%s", why);
        return;
    }
    info->available = NUE_TRUE;
    std::snprintf(info->reason, sizeof(info->reason), temporal ? "needs depth, motion vectors, jitter" : "colour only");
#else
    (void)gfx;
    std::snprintf(info->reason, sizeof(info->reason), "libnue built without the graphics module (NUE_WITH_GFX=OFF)");
#endif
}
void spatial_probe(nue_gfx gfx, nue_upscaler_info* info) { probe(gfx, info, false); }
void temporal_probe(nue_gfx gfx, nue_upscaler_info* info) { probe(gfx, info, true); }

nue_result check_desc(const nue_upscale_desc* desc, bool temporal) {
    if (temporal && (desc->flags & NUE_UPSCALE_LOW_RES_MOTION))
        return nuei::fail(NUE_ERR_UNSUPPORTED, "MetalFX Temporal: motion vectors at the output size are not wired");
    return NUE_OK;
}

nue_result create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out, bool temporal) {
    const nue_result r = check_desc(desc, temporal);
    if (NUE_FAILED(r)) return r;
#if defined(NUE_HAS_GFX)
    auto* im = new Impl();
    im->gfx = gfx;
    im->desc = *desc;
    im->temporal = temporal;
    im->render_w = rw;
    im->render_h = rh;
    *out = im;
    return NUE_OK;
#else
    (void)gfx;
    (void)rw;
    (void)rh;
    (void)out;
    return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s': libnue built without the graphics module", nue_upscaler_name(desc->upscaler));
#endif
}
nue_result spatial_create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out) { return create(gfx, desc, rw, rh, out, false); }
nue_result temporal_create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out) { return create(gfx, desc, rw, rh, out, true); }

void destroy(void* impl) {
    // The scaler objects are released when the last native pass holding them has run (shared_ptr + ARC); the bgfx objects stay until bgfx shuts down unless
    // destroyed on the render thread (documented in src/upscale/README.md).
    delete static_cast<Impl*>(impl);
}

nue_result configure(void* impl, const nue_upscale_desc* desc, int32_t rw, int32_t rh) {
    auto* im = static_cast<Impl*>(impl);
    const nue_result r = check_desc(desc, im->temporal);
    if (NUE_FAILED(r)) return r;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
    im->reset_next = true;
    im->scaler = std::make_shared<Scaler>();   // a new scaler for the new configuration
    return NUE_OK;
}

nue_result dispatch(void* impl, const nue_upscale_inputs* in) {
    auto* im = static_cast<Impl*>(impl);
#if defined(NUE_HAS_GFX)
    nue_gfx_native n;
    std::memset(&n, 0, sizeof(n));
    n.struct_size = sizeof(n);
    if (NUE_FAILED(nue_gfx_get_native(im->gfx, &n)) || !n.bgfx_initialized || n.renderer != NUE_RENDERER_METAL) return NUE_OK_NOOP;
    if (im->scaler->failed) return nuei::fail(NUE_ERR_UNSUPPORTED, "MetalFX: %s", im->scaler->why);
    const int32_t ow = im->desc.output_width, oh = im->desc.output_height;
    const int32_t rw = in->color_width > 0 ? in->color_width : im->render_w, rh = in->color_height > 0 ? in->color_height : im->render_h;
    if (in->output_x + ow > 65535 || in->output_y + oh > 65535) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: destination rectangle out of range");
    Gpu& g = im->gpu;
    if (g.ready && g.generation != n.generation) g = Gpu();
    if (!g.ready) {
        if (!create_gpu(g)) return nuei::fail(NUE_ERR_UNSUPPORTED, "MetalFX: cannot create its copy program");
        g.generation = n.generation;
        g.ready = true;
    }
    if (g.ow != ow || g.oh != oh) {
        if (bgfx::isValid(g.out)) bgfx::destroy(g.out);
        g.out = bgfx::createTexture2D(uint16_t(ow), uint16_t(oh), false, 1, bgfx::TextureFormat::RGBA16F,
                                      BGFX_TEXTURE_RT | BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
        g.ow = ow;
        g.oh = oh;
        im->reset_next = true;
        if (!bgfx::isValid(g.out)) return nuei::fail(NUE_ERR_OUT_OF_MEMORY, "MetalFX: cannot create its %dx%d output", ow, oh);
    }
    auto* pd = new PassData();
    pd->scaler = im->scaler;
    pd->is_temporal = im->temporal;
    pd->flags = im->desc.flags;
    pd->color = in->color;
    pd->depth = in->depth;
    pd->motion = in->motion;
    pd->output = g.out.idx;
    pd->rw = rw;
    pd->rh = rh;
    pd->ow = ow;
    pd->oh = oh;
    pd->jx = in->jitter_x;
    pd->jy = in->jitter_y;
    pd->reset = im->reset_next || (in->flags & NUE_UPSCALE_RESET_HISTORY) != 0;
    if (NUE_FAILED(nue_gfx_schedule_native_pass(im->gfx, kViewPass, native_pass, pd))) {
        delete pd;
        return nuei::fail(NUE_ERR_UNSUPPORTED, "MetalFX: the gfx module cannot run a native Metal pass here");
    }
    im->reset_next = false;
    bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
    if (in->output != NUE_UPSCALE_OUTPUT_BACKBUFFER) {
        const bgfx::TextureHandle ot = {uint16_t(in->output)};
        target = bgfx::createFrameBuffer(1, &ot, false);
        if (!bgfx::isValid(target)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: output texture %u is not a render target", in->output);
    }
    const float params[12] = {float(ow), float(oh), 1.0f / float(ow), 1.0f / float(oh), float(ow), float(oh), 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    bgfx::setViewName(kViewCopy, "nue metalfx copy");
    bgfx::setViewRect(kViewCopy, uint16_t(in->output_x), uint16_t(in->output_y), uint16_t(ow), uint16_t(oh));
    bgfx::setViewFrameBuffer(kViewCopy, target);
    bgfx::setViewClear(kViewCopy, BGFX_CLEAR_NONE);
    bgfx::setViewTransform(kViewCopy, nullptr, nullptr);
    bgfx::setUniform(g.u_params, params, 3);
    bgfx::setTexture(0, g.s_color, g.out, kPointClamp);
    bgfx::setVertexBuffer(0, g.vb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::submit(kViewCopy, g.copy);
    if (bgfx::isValid(target)) bgfx::destroy(target);
    ++im->frames;
    return NUE_OK;
#else
    (void)im;
    (void)in;
    return NUE_ERR_UNSUPPORTED;
#endif
}

nue_result stats(void* impl, nue_upscale_stats* out) {
    out->frames_rendered = static_cast<Impl*>(impl)->frames;
    return NUE_OK;
}

}  // namespace

extern const nue_upscaler_ops kMetalFxSpatial, kMetalFxTemporal;
const nue_upscaler_ops kMetalFxSpatial = {sizeof(nue_upscaler_ops), NUE_UPSCALER_METALFX_SPATIAL, "MetalFX Spatial", spatial_probe, spatial_create, destroy,
                                          configure, dispatch, stats, nullptr};
const nue_upscaler_ops kMetalFxTemporal = {sizeof(nue_upscaler_ops), NUE_UPSCALER_METALFX_TEMPORAL, "MetalFX Temporal", temporal_probe, temporal_create,
                                           destroy, configure, dispatch, stats, nullptr};

}  // namespace nueup
#endif  // __APPLE__
