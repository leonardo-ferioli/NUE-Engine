// FSR 2 (src/upscale/fsr2) on a real GPU WITHOUT a window (NUE_GFX_OFFSCREEN): a static scene with detail finer than the render resolution is drawn at the render
// size with the jitter nue_upscale_get_jitter gives, constant depth, zero motion; after enough frames FSR 2's output must be much closer to the scene sampled at
// the output resolution than a bilinear upscale of one frame. Then the same scene panning with exact motion vectors. Nothing is shown.
// Renderers: Direct3D 11, Direct3D 12, Vulkan when they start; others are skipped.
#include "nue_test.h"
#include "test_env.h"

#include "reference.h"

#include <bgfx/bgfx.h>

#include <cmath>
#include <cstring>
#include <vector>

using namespace nueup::ref;

namespace {

constexpr int kRw = 128, kRh = 96, kOw = 256, kOh = 192;
constexpr float kPi = 3.14159265f;

// The scene, in OUTPUT pixel units (period 5 and 6 output pixels: 2.5 and 3 render pixels, barely above the render Nyquist limit); `shift` pans it.
float scene(float x, float y, float shift) {
    x -= shift;
    return 0.5f + 0.4f * std::sin(2.0f * kPi * x / 5.0f) * std::cos(2.0f * kPi * y / 6.0f);
}

// One frame at the render size: render pixel (i, j) holds the scene at the un-jittered render position (i + 0.5 - jx, j + 0.5 - jy) (FSR 2's convention,
// ffx_fsr2_upsample.h), i.e. at output position * 2.
std::vector<uint8_t> render_frame(float jx, float jy, float shift) {
    std::vector<uint8_t> px(size_t(kRw) * kRh * 4);
    const float sx = float(kOw) / float(kRw), sy = float(kOh) / float(kRh);
    for (int j = 0; j < kRh; ++j)
        for (int i = 0; i < kRw; ++i) {
            const float v = scene((float(i) + 0.5f - jx) * sx, (float(j) + 0.5f - jy) * sy, shift);
            const uint8_t b = uint8_t(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f));
            uint8_t* p = &px[(size_t(j) * kRw + i) * 4];
            p[0] = p[1] = p[2] = b;
            p[3] = 255;
        }
    return px;
}

uint16_t half_of(float f) {   // exact for the small values used here
    if (f == 0.0f) return 0;
    uint32_t x;
    std::memcpy(&x, &f, 4);
    const uint32_t sign = (x >> 16) & 0x8000u;
    const int32_t exp = int32_t((x >> 23) & 0xFFu) - 127 + 15;
    const uint32_t mant = (x & 0x7FFFFFu) >> 13;
    return uint16_t(sign | (uint32_t(exp) << 10) | mant);
}

void present_frames(nue_gfx g, int n) {
    for (int i = 0; i < n; ++i) {
        uint32_t f = 0;
        nue_gfx_present(g, &f);
    }
}

// Mean absolute error of an RGBA8 output-size image (R channel) against the scene sampled at the output pixel centres, ignoring a border of 8 pixels.
float error_vs_scene(const std::vector<uint8_t>& out, float shift) {
    double sum = 0.0;
    int n = 0;
    for (int y = 8; y < kOh - 8; ++y)
        for (int x = 8; x < kOw - 8; ++x) {
            sum += std::fabs(out[(size_t(y) * kOw + x) * 4] / 255.0 - scene(float(x) + 0.5f, float(y) + 0.5f, shift));
            ++n;
        }
    return float(sum / n);
}

float error_of_bilinear(float shift) {
    const std::vector<uint8_t> f = render_frame(0.0f, 0.0f, shift);
    Image src(kRw, kRh);
    for (int j = 0; j < kRh; ++j)
        for (int i = 0; i < kRw; ++i) {
            const float v = f[(size_t(j) * kRw + i) * 4] / 255.0f;
            src.set(i, j, {v, v, v});
        }
    const Image b = bilinear(src, kOw, kOh);
    std::vector<uint8_t> out(size_t(kOw) * kOh * 4);
    for (int y = 0; y < kOh; ++y)
        for (int x = 0; x < kOw; ++x) out[(size_t(y) * kOw + x) * 4] = uint8_t(std::lround(b.get(x, y).r * 255.0f));
    return error_vs_scene(out, shift);
}

struct Run {
    float error = 1.0f;
    bool ok = false;
};

// Runs FSR 2 for `frames` frames; pan = output pixels per frame (motion vectors: current minus previous position in render pixels).
Run run_fsr2(nue_gfx g, int frames, float pan, float sharpness) {
    Run r;
    nue_upscale_desc d;
    NUE_STRUCT_INIT(&d);
    d.upscaler = NUE_UPSCALER_FSR2;
    d.quality = NUE_UPSCALE_CUSTOM;
    d.custom_scale = 2.0f;
    d.output_width = kOw;
    d.output_height = kOh;
    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER;
    d.sharpness = sharpness;
    nue_upscale up = nullptr;
    if (NUE_FAILED(nue_upscale_create(g, &d, &up))) {
        std::printf("    FSR 2 create failed: %s\n", nue_get_last_error_message());
        CHECK(false);
        return r;
    }
    int32_t rw = 0, rh = 0;
    nue_upscale_get_render_size(up, &rw, &rh);
    CHECK_EQ(rw, kRw);
    CHECK_EQ(rh, kRh);

    bgfx::TextureHandle color = bgfx::createTexture2D(kRw, kRh, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    std::vector<float> depth_px(size_t(kRw) * kRh, 0.5f);
    bgfx::TextureHandle depth = bgfx::createTexture2D(kRw, kRh, false, 1, bgfx::TextureFormat::R32F, 0, bgfx::copy(depth_px.data(), uint32_t(depth_px.size() * 4)));
    std::vector<uint16_t> mv_px(size_t(kRw) * kRh * 2, 0);   // RG16F
    const float mv_render = pan * float(kRw) / float(kOw);   // nue_upscale_inputs.motion: current minus previous position, render pixels
    for (size_t i = 0; i < mv_px.size(); i += 2) mv_px[i] = half_of(mv_render);
    bgfx::TextureHandle motion = bgfx::createTexture2D(kRw, kRh, false, 1, bgfx::TextureFormat::RG16F, 0, bgfx::copy(mv_px.data(), uint32_t(mv_px.size() * 2)));
    bgfx::TextureHandle target = bgfx::createTexture2D(kOw, kOh, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
    bgfx::TextureHandle back = bgfx::createTexture2D(kOw, kOh, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    present_frames(g, 2);

    std::vector<uint8_t> out(size_t(kOw) * kOh * 4, 0);
    bool dispatched = true;
    for (int f = 0; f < frames; ++f) {
        float jx = 0.0f, jy = 0.0f;
        nue_upscale_get_jitter(up, uint32_t(f), &jx, &jy);
        const float shift = pan * float(f);
        const std::vector<uint8_t> px = render_frame(jx, jy, shift);
        bgfx::updateTexture2D(color, 0, 0, 0, 0, kRw, kRh, bgfx::copy(px.data(), uint32_t(px.size())));
        nue_upscale_inputs in;
        NUE_STRUCT_INIT(&in);
        in.color = color.idx;
        in.depth = depth.idx;
        in.motion = motion.idx;
        in.exposure = in.reactive = NUE_UPSCALE_NO_TEXTURE;
        in.output = target.idx;
        in.jitter_x = jx;
        in.jitter_y = jy;
        in.delta_time_ms = 16.6f;
        in.near_z = 0.1f;
        in.far_z = 100.0f;
        in.fov_y_radians = 1.0f;
        if (f == 0) in.flags = NUE_UPSCALE_RESET_HISTORY;
        const nue_result res = nue_upscale_dispatch(up, &in);
        if (res != NUE_OK) {
            std::printf("    dispatch failed: %s\n", nue_get_last_error_message());
            dispatched = false;
            break;
        }
        if (f == frames - 1) {
            bgfx::TextureRegion dst_region, src_region;
            dst_region.init(back);
            src_region.init(target);
            bgfx::blit(250, dst_region, src_region);
            bgfx::read(dst_region, out.data());
        }
        present_frames(g, 1);
    }
    CHECK(dispatched);
    present_frames(g, 8);
    if (dispatched) {
        r.error = error_vs_scene(out, pan * float(frames - 1));
        r.ok = true;
    }
    nue_upscale_destroy(up);
    bgfx::destroy(back);
    bgfx::destroy(target);
    bgfx::destroy(motion);
    bgfx::destroy(depth);
    bgfx::destroy(color);
    present_frames(g, 2);
    return r;
}

void run_on(nue_renderer rend) {
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = rend;
    gd.flags = NUE_GFX_OFFSCREEN;
    gd.width = kOw;
    gd.height = kOh;
    nue_gfx g = nullptr;
    if (NUE_FAILED(nue_gfx_create(&gd, &g)) || !g) {
        std::printf("  %s: offscreen context not available here (%s): skipped\n", nue_renderer_name(rend), nue_get_last_error_message());
        return;
    }
    std::printf("  %s offscreen\n", nue_renderer_name(rend));
    nue_upscaler_info infos[16];
    for (auto& i : infos) NUE_STRUCT_INIT(&i);
    uint32_t n = 0;
    nue_upscale_list(g, infos, 16, &n);
    for (uint32_t i = 0; i < n && i < 16; ++i)
        if (infos[i].id == NUE_UPSCALER_FSR2) {
            std::printf("    FSR 2 listed: available=%d (%s)\n", int(infos[i].available), infos[i].reason);
            CHECK(infos[i].available);
        }

    const float bil = error_of_bilinear(0.0f);
    const Run one = run_fsr2(g, 1, 0.0f, 0.0f);
    const Run still = run_fsr2(g, 48, 0.0f, 0.0f);
    const Run sharp = run_fsr2(g, 48, 0.0f, 0.5f);
    const Run pan = run_fsr2(g, 48, 0.5f, 0.0f);
    std::printf("    mean error vs the scene at output resolution: bilinear of one frame %.4f, FSR 2 after 1 frame %.4f, after 48 still %.4f, "
                "with RCAS %.4f, panning 0.5 px/frame %.4f\n",
                double(bil), double(one.error), double(still.error), double(sharp.error), double(pan.error));
    CHECK(one.ok && still.ok && sharp.ok && pan.ok);
    CHECK(still.error < bil * 0.6f);   // accumulation resolves detail one frame cannot
    CHECK(still.error < one.error);
    CHECK(pan.error < bil);            // with exact motion vectors the history follows the pan
    CHECK(sharp.error < bil);
    // absolute guards measured on 2026-12-13 (AMD Radeon, D3D11/12/Vulkan identical: 0.0428 still, 0.0302 RCAS, 0.0638 pan); a jitter of the wrong sign gives 0.17
    CHECK(still.error < 0.055f);
    CHECK(sharp.error < 0.045f);
    CHECK(pan.error < 0.08f);
    nue_gfx_destroy(g);
}

}  // namespace

TEST_CASE(fsr2_accumulates_detail_on_the_gpu) {
    nue_test::Engine e;
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    run_on(NUE_RENDERER_VULKAN);
}

TEST_MAIN_BEGIN
    RUN(fsr2_accumulates_detail_on_the_gpu);
TEST_MAIN_END
