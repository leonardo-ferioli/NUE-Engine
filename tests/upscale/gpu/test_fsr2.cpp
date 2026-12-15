// FSR 2 (src/upscale/fsr2) on a real GPU WITHOUT a window (NUE_GFX_OFFSCREEN): a static scene with detail finer than the render resolution is drawn at the render
// size with the jitter nue_upscale_get_jitter gives, a depth gradient, zero motion; after enough frames FSR 2's output must be much closer to the scene sampled at
// the output resolution than a bilinear upscale of one frame. Then the same scene panning with exact motion vectors, and the HDR and inverted-depth permutations
// (HDR colour x8 into an RGBA16F target; inverted depth 1 - d must give what standard depth gives). Nothing is shown.
// Renderers: Direct3D 11, Direct3D 12, Vulkan when they start; others are skipped.
#include "nue_test.h"
#include "test_env.h"

#include "reference.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

using namespace nueup::ref;

namespace {

constexpr int kRw = 128, kRh = 96, kOw = 256, kOh = 192;
constexpr float kPi = 3.14159265f;

// The scene, in OUTPUT pixel units (period 5 and 6 output pixels: 2.5 and 3 render pixels, barely above the render Nyquist limit); `shift` pans it.
// Layered scene (g_layered): a box of output pixels [kBoxLeft + shift, kBoxRight + shift) x [kBoxTop, kBoxBottom) in front (near) moves with `shift`, the
// rest is a static background (far) with another pattern; the box uncovers and covers background, so depth decides what FSR 2 keeps (depth clip). Set by
// run_fsr2 for one run.
bool g_layered = false;
constexpr float kBoxLeft = 64.0f, kBoxRight = 128.0f, kBoxTop = 64.0f, kBoxBottom = 128.0f;
bool in_box(float x, float y, float shift) { return y >= kBoxTop && y < kBoxBottom && x >= kBoxLeft + shift && x < kBoxRight + shift; }

float scene(float x, float y, float shift) {
    if (g_layered && !in_box(x, y, shift)) return 0.5f + 0.4f * std::cos(2.0f * kPi * x / 7.0f) * std::sin(2.0f * kPi * y / 9.0f);
    x -= shift;
    return 0.5f + 0.4f * std::sin(2.0f * kPi * x / 5.0f) * std::cos(2.0f * kPi * y / 6.0f);
}

uint16_t half_of(float f) {   // truncating, normal range only: enough for the values used here (0.1 .. 8)
    if (f == 0.0f) return 0;
    uint32_t x;
    std::memcpy(&x, &f, 4);
    const uint32_t sign = (x >> 16) & 0x8000u;
    const int32_t exp = int32_t((x >> 23) & 0xFFu) - 127 + 15;
    const uint32_t mant = (x & 0x7FFFFFu) >> 13;
    return uint16_t(sign | (uint32_t(exp) << 10) | mant);
}

float float_of_half(uint16_t h) {
    const uint32_t sign = uint32_t(h & 0x8000u) << 16, exp = (h >> 10) & 0x1Fu, mant = h & 0x3FFu;
    float f;
    if (exp == 0) {
        f = std::ldexp(float(mant), -24);
    } else if (exp == 31) {
        f = mant ? NAN : INFINITY;
    } else {
        const uint32_t x = ((exp - 15u + 127u) << 23) | (mant << 13);
        std::memcpy(&f, &x, 4);
    }
    return sign ? -f : f;
}

// One frame at the render size: render pixel (i, j) holds the scene at the un-jittered render position (i + 0.5 - jx, j + 0.5 - jy) (FSR 2's convention,
// ffx_fsr2_upsample.h), i.e. at output position * 2. hdr = 0: RGBA8 (bytes); hdr > 0: RGBA16F with the scene times hdr.
std::vector<uint8_t> render_frame(float jx, float jy, float shift, float hdr = 0.0f) {
    const size_t texel = hdr > 0.0f ? 8 : 4;
    std::vector<uint8_t> px(size_t(kRw) * kRh * texel);
    const float sx = float(kOw) / float(kRw), sy = float(kOh) / float(kRh);
    for (int j = 0; j < kRh; ++j)
        for (int i = 0; i < kRw; ++i) {
            const float v = scene((float(i) + 0.5f - jx) * sx, (float(j) + 0.5f - jy) * sy, shift);
            uint8_t* p = &px[(size_t(j) * kRw + i) * texel];
            if (hdr > 0.0f) {
                const uint16_t c[4] = {half_of(v * hdr), half_of(v * hdr), half_of(v * hdr), half_of(1.0f)};
                std::memcpy(p, c, 8);
            } else {
                const uint8_t b = uint8_t(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f));
                p[0] = p[1] = p[2] = b;
                p[3] = 255;
            }
        }
    return px;
}

// Device depth of render row j: a gradient (0.3 at the top, 0.7 at the bottom), or 1 - that with inverted depth.
// Layered: 0.2 in the box, 0.8 behind it (at the render pixel centre).
float depth_of(int i, int j, float shift, bool inverted) {
    const float xo = (float(i) + 0.5f) * float(kOw) / float(kRw), yo = (float(j) + 0.5f) * float(kOh) / float(kRh);
    const float d = g_layered ? (in_box(xo, yo, shift) ? 0.2f : 0.8f) : 0.3f + 0.4f * (float(j) + 0.5f) / float(kRh);
    return inverted ? 1.0f - d : d;
}

void present_frames(nue_gfx g, int n) {
    for (int i = 0; i < n; ++i) {
        uint32_t f = 0;
        nue_gfx_present(g, &f);
    }
}

// Mean absolute error of an output-size image (R channel, 0..1 scene units) against the scene sampled at the output pixel centres, ignoring a border of 8 pixels.
float error_vs_scene(const std::vector<float>& out, float shift) {
    double sum = 0.0;
    int n = 0;
    for (int y = 8; y < kOh - 8; ++y)
        for (int x = 8; x < kOw - 8; ++x) {
            sum += std::fabs(double(out[size_t(y) * kOw + x]) - double(scene(float(x) + 0.5f, float(y) + 0.5f, shift)));
            ++n;
        }
    return float(sum / n);
}

// Mean absolute difference of two output images, same border.
float difference(const std::vector<float>& a, const std::vector<float>& b) {
    double sum = 0.0;
    int n = 0;
    for (int y = 8; y < kOh - 8; ++y)
        for (int x = 8; x < kOw - 8; ++x) {
            sum += std::fabs(double(a[size_t(y) * kOw + x]) - double(b[size_t(y) * kOw + x]));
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
    std::vector<float> out(size_t(kOw) * kOh);
    for (int y = 0; y < kOh; ++y)
        for (int x = 0; x < kOw; ++x) out[size_t(y) * kOw + x] = float(std::lround(b.get(x, y).r * 255.0f)) / 255.0f;
    return error_vs_scene(out, shift);
}

struct Run {
    float error = 1.0f;
    float max_value = 0.0f;    // largest R in the output (scene units times hdr)
    std::vector<float> out;    // R channel, scene units
    bool ok = false;
};

struct Opts {
    int frames = 48;
    float pan = 0.0f;          // output pixels per frame (motion vectors: current minus previous position in render pixels)
    float sharpness = 0.0f;
    float hdr = 0.0f;          // > 0: NUE_UPSCALE_HDR, colour = scene * hdr in RGBA16F, RGBA16F target
    bool inverted = false;     // NUE_UPSCALE_INVERTED_DEPTH, depth 1 - d
    bool depth_mismatch = false;   // control: the flag says inverted, the depth is standard (or the other way round)
    float exposure = 0.0f;     // nue_upscale_inputs.exposure_value (0 = 1)
    bool layered = false;      // g_layered
};

Run run_fsr2(nue_gfx g, const Opts& o) {
    g_layered = o.layered;
    const int frames = o.frames;
    const float pan = o.pan;
    const bool hdr = o.hdr > 0.0f;
    Run r;
    nue_upscale_desc d;
    NUE_STRUCT_INIT(&d);
    d.upscaler = NUE_UPSCALER_FSR2;
    d.quality = NUE_UPSCALE_CUSTOM;
    d.custom_scale = 2.0f;
    d.output_width = kOw;
    d.output_height = kOh;
    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER;
    d.sharpness = o.sharpness;
    d.flags = (hdr ? NUE_UPSCALE_HDR : 0u) | (o.inverted ? NUE_UPSCALE_INVERTED_DEPTH : 0u);
    nue_upscale up = nullptr;
    if (NUE_FAILED(nue_upscale_create(g, &d, &up))) {
        std::printf("    FSR 2 create failed: %s\n", nue_get_last_error_message());
        CHECK(false);
        g_layered = false;
        return r;
    }
    int32_t rw = 0, rh = 0;
    nue_upscale_get_render_size(up, &rw, &rh);
    CHECK_EQ(rw, kRw);
    CHECK_EQ(rh, kRh);

    const bgfx::TextureFormat::Enum fmt = hdr ? bgfx::TextureFormat::RGBA16F : bgfx::TextureFormat::RGBA8;
    bgfx::TextureHandle color = bgfx::createTexture2D(kRw, kRh, false, 1, fmt, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    // depth and motion follow the scene every frame (the layered box moves); motion: current minus previous position in render pixels
    bgfx::TextureHandle depth = bgfx::createTexture2D(kRw, kRh, false, 1, bgfx::TextureFormat::R32F, 0);
    bgfx::TextureHandle motion = bgfx::createTexture2D(kRw, kRh, false, 1, bgfx::TextureFormat::RG16F, 0);
    const float mv_render = pan * float(kRw) / float(kOw);
    const bool depth_inverted = o.inverted != o.depth_mismatch;
    bgfx::TextureHandle target = bgfx::createTexture2D(kOw, kOh, false, 1, fmt, BGFX_TEXTURE_RT);
    bgfx::TextureHandle back = bgfx::createTexture2D(kOw, kOh, false, 1, fmt, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    present_frames(g, 2);

    std::vector<uint8_t> out(size_t(kOw) * kOh * (hdr ? 8 : 4), 0);
    bool dispatched = true;
    for (int f = 0; f < frames; ++f) {
        float jx = 0.0f, jy = 0.0f;
        nue_upscale_get_jitter(up, uint32_t(f), &jx, &jy);
        const float shift = pan * float(f);
        const std::vector<uint8_t> px = render_frame(jx, jy, shift, o.hdr);
        bgfx::updateTexture2D(color, 0, 0, 0, 0, kRw, kRh, bgfx::copy(px.data(), uint32_t(px.size())));
        std::vector<float> depth_px(size_t(kRw) * kRh);
        std::vector<uint16_t> mv_px(size_t(kRw) * kRh * 2, 0);   // RG16F
        for (int j = 0; j < kRh; ++j)
            for (int i = 0; i < kRw; ++i) {
                depth_px[size_t(j) * kRw + i] = depth_of(i, j, shift, depth_inverted);
                const float xo = (float(i) + 0.5f) * float(kOw) / float(kRw), yo = (float(j) + 0.5f) * float(kOh) / float(kRh);
                if (!g_layered || in_box(xo, yo, shift)) mv_px[(size_t(j) * kRw + i) * 2] = half_of(mv_render);
            }
        bgfx::updateTexture2D(depth, 0, 0, 0, 0, kRw, kRh, bgfx::copy(depth_px.data(), uint32_t(depth_px.size() * 4)));
        bgfx::updateTexture2D(motion, 0, 0, 0, 0, kRw, kRh, bgfx::copy(mv_px.data(), uint32_t(mv_px.size() * 2)));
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
        in.exposure_value = o.exposure;
        in.near_z = 0.1f;   // the same planes for inverted depth (fsr2.cpp takes min / max, as AMD does)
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
        r.out.resize(size_t(kOw) * kOh);
        for (size_t i = 0; i < r.out.size(); ++i) {
            float v;
            if (hdr) {
                uint16_t h;
                std::memcpy(&h, &out[i * 8], 2);
                v = float_of_half(h);
            } else {
                v = float(out[i * 4]) / 255.0f;
            }
            r.max_value = std::max(r.max_value, v);
            r.out[i] = hdr ? v / o.hdr : v;
        }
        r.error = error_vs_scene(r.out, pan * float(frames - 1));
        r.ok = true;
    }
    nue_upscale_destroy(up);
    bgfx::destroy(back);
    bgfx::destroy(target);
    bgfx::destroy(motion);
    bgfx::destroy(depth);
    bgfx::destroy(color);
    present_frames(g, 2);
    g_layered = false;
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
    Opts o;
    o.frames = 1;
    const Run one = run_fsr2(g, o);
    o.frames = 48;
    const Run still = run_fsr2(g, o);
    o.sharpness = 0.5f;
    const Run sharp = run_fsr2(g, o);
    o.sharpness = 0.0f;
    o.pan = 0.5f;
    const Run pan = run_fsr2(g, o);
    // depth matters: a near box moving 1.5 px/frame over a far static background (disocclusion); inverted depth must give what standard depth gives, and
    // depth that contradicts the flag must change the result
    Opts l;
    l.pan = 1.5f;
    l.layered = true;
    l.frames = 1;
    const Run lay_one = run_fsr2(g, l);
    l.frames = 48;
    const Run lay = run_fsr2(g, l);
    l.inverted = true;
    const Run lay_inv = run_fsr2(g, l);
    l.depth_mismatch = true;
    const Run lay_wrong = run_fsr2(g, l);
    // HDR: the scene x8 with exposure 1/8 (AMD tonemaps the history; exposure brings the scene back to the range it is tuned for)
    Opts h;
    h.hdr = 8.0f;
    h.exposure = 0.125f;
    const Run still_hdr = run_fsr2(g, h);
    h.sharpness = 0.5f;
    const Run sharp_hdr = run_fsr2(g, h);
    h.sharpness = 0.0f;
    h.pan = 1.5f;
    h.layered = true;
    h.inverted = true;
    const Run lay_hdr_inv = run_fsr2(g, h);
    std::printf("    mean error vs the scene at output resolution: bilinear of one frame %.4f, FSR 2 after 1 frame %.4f, after 48 still %.4f, "
                "with RCAS %.4f, panning 0.5 px/frame %.4f\n",
                double(bil), double(one.error), double(still.error), double(sharp.error), double(pan.error));
    CHECK(one.ok && still.ok && sharp.ok && pan.ok && lay_one.ok && lay.ok && lay_inv.ok && lay_wrong.ok && still_hdr.ok && sharp_hdr.ok && lay_hdr_inv.ok);
    if (!(lay.ok && lay_inv.ok && lay_wrong.ok)) {
        nue_gfx_destroy(g);
        return;
    }
    const float inv_diff = difference(lay_inv.out, lay.out), wrong_diff = difference(lay_wrong.out, lay.out);
    std::printf("    moving box: 1 frame %.4f, 48 frames %.4f; inverted depth %.4f (mean difference from standard %.5f); depth contradicting the flag %.4f "
                "(difference %.5f)\n",
                double(lay_one.error), double(lay.error), double(lay_inv.error), double(inv_diff), double(lay_wrong.error), double(wrong_diff));
    std::printf("    HDR x8, exposure 1/8: still %.4f (largest value %.2f), with RCAS %.4f, moving box with inverted depth %.4f\n", double(still_hdr.error),
                double(still_hdr.max_value), double(sharp_hdr.error), double(lay_hdr_inv.error));
    CHECK(still.error < bil * 0.6f);   // accumulation resolves detail one frame cannot
    CHECK(still.error < one.error);
    CHECK(pan.error < bil);            // with exact motion vectors the history follows the pan
    CHECK(sharp.error < bil);
    CHECK(lay.error < lay_one.error);
    CHECK(inv_diff < 0.001f);          // the inverted-depth permutation sees the same scene
    CHECK(wrong_diff > 4.0f * inv_diff + 0.0005f);   // and depth is really read
    CHECK(lay_wrong.error > lay.error);
    CHECK(still_hdr.max_value > 4.0f);   // values above 1 survive (scene peaks at 7.2)
    // absolute guards measured on 2026-12-15 (AMD Radeon, D3D11/12/Vulkan identical: 0.0428 still, 0.0302 RCAS, 0.0638 pan, 0.0363 box, 0.0463 HDR still);
    // a jitter of the wrong sign gives 0.17
    CHECK(still.error < 0.055f);
    CHECK(sharp.error < 0.045f);
    CHECK(pan.error < 0.08f);
    CHECK(lay.error < 0.045f);
    CHECK(still_hdr.error < 0.06f);
    CHECK(sharp_hdr.error < 0.06f);
    CHECK(lay_hdr_inv.error < lay_one.error);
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
