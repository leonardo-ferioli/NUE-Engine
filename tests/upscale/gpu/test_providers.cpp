// The spatial upscalers of src/upscale on a real GPU WITHOUT a window (NUE_GFX_OFFSCREEN): every provider upscales a test image through nue_upscale_dispatch,
// the result is read back and compared pixel by pixel with the CPU reference (src/upscale/reference.h, the same math in full precision). Also the destination
// rectangle (output_x / output_y): pixels outside it stay untouched. Nothing is shown and no sound plays.
// Renderers: Direct3D 11, Direct3D 12 and Vulkan when the machine can start them; one that cannot start is reported and skipped. Owner: the upscale module.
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

constexpr int kSrcW = 16, kSrcH = 12;

// A source with flat areas, a gradient, a hard vertical edge, a diagonal and colour, in 8-bit steps (the reference gets the same quantised values).
std::vector<uint8_t> make_source(int w = kSrcW, int h = kSrcH) {
    std::vector<uint8_t> px(size_t(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &px[(size_t(y) * w + x) * 4];
            const int edge = x < 8 ? 40 : 210;
            const int diag = x > y ? 200 : 60;
            const int grad = 20 + x * 13;
            p[0] = uint8_t(edge);
            p[1] = uint8_t(diag);
            p[2] = uint8_t(std::min(grad, 255));
            p[3] = 255;
        }
    return px;
}

Image to_image(const std::vector<uint8_t>& px, int w, int h) {
    Image im(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = &px[(size_t(y) * w + x) * 4];
            im.set(x, y, {p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f});
        }
    return im;
}

void present_frames(nue_gfx g, int n) {
    for (int i = 0; i < n; ++i) {
        uint32_t f = 0;
        nue_gfx_present(g, &f);
    }
}

struct Case {
    nue_upscaler id;
    int dst_w, dst_h;
    float tolerance;   // in 0..1, per channel: 2/255 = 8-bit rounding of the target plus the GPU's bilinear weight precision (measured worst 0.76/255)
};

// Runs one provider: render `src` at its size into an RGBA8 target of (tw, th), destination rectangle (ox, oy, dw, dh), and reads the whole target back.
// cw, ch: nue_upscale_inputs.color_width / color_height (0 = the handle's render size).
bool run_provider(nue_gfx g, nue_upscaler id, bgfx::TextureHandle src, int dw, int dh, int tw, int th, int ox, int oy, std::vector<uint8_t>& out, int cw = 0,
                  int ch = 0) {
    nue_upscale_desc d;
    NUE_STRUCT_INIT(&d);
    d.upscaler = id;
    d.quality = NUE_UPSCALE_CUSTOM;
    d.custom_scale = float(dw) / float(kSrcW);
    d.output_width = dw;
    d.output_height = dh;
    d.sharpness = 0.8f;
    nue_upscale up = nullptr;
    if (NUE_FAILED(nue_upscale_create(g, &d, &up))) {
        std::printf("    %s: create failed: %s\n", nue_upscaler_name(id), nue_get_last_error_message());
        return false;
    }
    int32_t rw = 0, rh = 0;
    nue_upscale_get_render_size(up, &rw, &rh);
    CHECK_EQ(rw, (id == NUE_UPSCALER_CAS) ? dw : kSrcW);
    CHECK_EQ(rh, (id == NUE_UPSCALER_CAS) ? dh : kSrcH);

    bgfx::TextureHandle target = bgfx::createTexture2D(uint16_t(tw), uint16_t(th), false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
    bgfx::TextureHandle back = bgfx::createTexture2D(uint16_t(tw), uint16_t(th), false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    bgfx::FrameBufferHandle clear_fb = bgfx::createFrameBuffer(1, &target, false);
    present_frames(g, 2);   // the textures exist on the GPU

    // clear the whole target (the letterbox bars), upscale into the rectangle, copy, read
    bgfx::setViewFrameBuffer(10, clear_fb);
    bgfx::setViewRect(10, 0, 0, uint16_t(tw), uint16_t(th));
    bgfx::setViewClear(10, BGFX_CLEAR_COLOR, 0x102030ffu);
    bgfx::touch(10);
    nue_upscale_inputs in;
    NUE_STRUCT_INIT(&in);
    in.color = src.idx;
    in.depth = in.motion = in.exposure = in.reactive = NUE_UPSCALE_NO_TEXTURE;
    in.output = target.idx;
    in.output_x = ox;
    in.output_y = oy;
    in.color_width = cw;
    in.color_height = ch;
    const nue_result r = nue_upscale_dispatch(up, &in);
    CHECK_EQ(r, NUE_OK);
    bgfx::TextureRegion dst_region, src_region;
    dst_region.init(back);
    src_region.init(target);
    bgfx::blit(250, dst_region, src_region);   // after the upscale views 248/249
    out.assign(size_t(tw) * th * 4, 0);
    bgfx::read(dst_region, out.data());
    present_frames(g, 8);

    nue_upscale_destroy(up);
    bgfx::destroy(clear_fb);
    bgfx::destroy(back);
    bgfx::destroy(target);
    present_frames(g, 2);
    return r == NUE_OK;
}

// SGSR 1 at the Android port's size (1920x864 -> 2400x1080, into an RGBA8 render target covering the whole target): the GPU time
// nue_upscale_get_stats reports (gpu_ms: bgfx's per-view timer, needs BGFX_DEBUG_PROFILER), median of 32 frames. On this desktop GPU it only shows
// whether a change saves work; the phone's number is measured on the phone. A busy edge-rich source (a checkerboard of 1-pixel stripes) so most pixels
// take SGSR's edge path.
float sgsr1_phone_gpu_ms(nue_gfx g) {
    constexpr int sw = 1920, sh = 864, ow = 2400, oh = 1080;
    nue_upscale_desc d;
    NUE_STRUCT_INIT(&d);
    d.upscaler = NUE_UPSCALER_SGSR1;
    d.quality = NUE_UPSCALE_CUSTOM;
    d.custom_scale = 1.25f;
    d.output_width = ow;
    d.output_height = oh;
    d.sharpness = 1.0f;
    nue_upscale up = nullptr;
    if (NUE_FAILED(nue_upscale_create(g, &d, &up))) return -1.0f;
    std::vector<uint8_t> px(size_t(sw) * sh * 4);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            uint8_t* p = &px[(size_t(y) * sw + x) * 4];
            p[0] = p[1] = p[2] = uint8_t(((x / 3 + y / 2) & 1) ? 200 : 40);
            p[3] = 255;
        }
    bgfx::TextureHandle src = bgfx::createTexture2D(sw, sh, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(px.data(), uint32_t(px.size())));
    bgfx::TextureHandle target = bgfx::createTexture2D(ow, oh, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
    bgfx::setDebug(BGFX_DEBUG_PROFILER);
    present_frames(g, 2);
    std::vector<float> ms;
    for (int f = 0; f < 40; ++f) {
        nue_upscale_inputs in;
        NUE_STRUCT_INIT(&in);
        in.color = src.idx;
        in.depth = in.motion = in.exposure = in.reactive = NUE_UPSCALE_NO_TEXTURE;
        in.output = target.idx;
        in.color_width = sw;
        in.color_height = sh;
        nue_upscale_dispatch(up, &in);
        present_frames(g, 1);
        nue_upscale_stats st;
        NUE_STRUCT_INIT(&st);
        if (f >= 8 && NUE_SUCCEEDED(nue_upscale_get_stats(up, &st)) && st.gpu_ms > 0.0f) ms.push_back(st.gpu_ms);
    }
    bgfx::setDebug(BGFX_DEBUG_NONE);
    nue_upscale_destroy(up);
    bgfx::destroy(target);
    bgfx::destroy(src);
    present_frames(g, 2);
    if (ms.empty()) return 0.0f;
    std::sort(ms.begin(), ms.end());
    return ms[ms.size() / 2];
}

void run_on(nue_renderer rend) {
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = rend;
    gd.flags = NUE_GFX_OFFSCREEN;
    gd.width = 64;
    gd.height = 48;
    nue_gfx g = nullptr;
    if (NUE_FAILED(nue_gfx_create(&gd, &g)) || !g) {
        std::printf("  %s: offscreen context not available here (%s): skipped\n", nue_renderer_name(rend), nue_get_last_error_message());
        return;
    }
    std::printf("  %s offscreen\n", nue_renderer_name(rend));

    // every spatial provider is available on a live renderer
    nue_upscaler_info infos[32];
    for (auto& i : infos) NUE_STRUCT_INIT(&i);
    uint32_t n = 0;
    CHECK_EQ(nue_upscale_list(g, infos, 32, &n), NUE_OK);
    int spatial_available = 0;
    for (uint32_t i = 0; i < n && i < 32; ++i)
        if ((infos[i].caps & NUE_UPSCALE_CAP_SPATIAL) && infos[i].available) ++spatial_available;
    CHECK_EQ(spatial_available, 7);

    const std::vector<uint8_t> src_px = make_source();
    const Image src_img = to_image(src_px, kSrcW, kSrcH);
    bgfx::TextureHandle src = bgfx::createTexture2D(kSrcW, kSrcH, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
                                                    bgfx::copy(src_px.data(), uint32_t(src_px.size())));
    // CAS works at 1:1 on a 32x24 image (its render size is the output size): give it a 32x24 source made by the reference bilinear
    const Image cas_src_img = bilinear(src_img, 32, 24);
    std::vector<uint8_t> cas_px(size_t(32) * 24 * 4);
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 32; ++x) {
            const Rgb c = cas_src_img.get(x, y);
            uint8_t* p = &cas_px[(size_t(y) * 32 + x) * 4];
            p[0] = uint8_t(std::lround(c.r * 255.0f));
            p[1] = uint8_t(std::lround(c.g * 255.0f));
            p[2] = uint8_t(std::lround(c.b * 255.0f));
            p[3] = 255;
        }
    const Image cas_in = to_image(cas_px, 32, 24);
    bgfx::TextureHandle cas_src = bgfx::createTexture2D(32, 24, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
                                                        bgfx::copy(cas_px.data(), uint32_t(cas_px.size())));

    const Case cases[] = {
        {NUE_UPSCALER_BILINEAR, 32, 24, 2.0f / 255.0f}, {NUE_UPSCALER_BICUBIC, 32, 24, 2.0f / 255.0f}, {NUE_UPSCALER_LANCZOS, 32, 24, 2.0f / 255.0f},
        {NUE_UPSCALER_CAS, 32, 24, 2.0f / 255.0f},      {NUE_UPSCALER_FSR1, 32, 24, 2.0f / 255.0f},    {NUE_UPSCALER_NIS, 32, 24, 2.0f / 255.0f},
        {NUE_UPSCALER_FSR1, 24, 18, 2.0f / 255.0f},     {NUE_UPSCALER_NIS, 24, 18, 2.0f / 255.0f},     {NUE_UPSCALER_SGSR1, 32, 24, 2.0f / 255.0f},
        {NUE_UPSCALER_SGSR1, 24, 18, 2.0f / 255.0f},
    };
    for (const Case& c : cases) {
        Image want;
        switch (c.id) {
            case NUE_UPSCALER_BILINEAR: want = bilinear(src_img, c.dst_w, c.dst_h); break;
            case NUE_UPSCALER_BICUBIC: want = bicubic(src_img, c.dst_w, c.dst_h); break;
            case NUE_UPSCALER_LANCZOS: want = lanczos(src_img, c.dst_w, c.dst_h); break;
            case NUE_UPSCALER_CAS: want = cas(cas_in, 0.8f); break;
            case NUE_UPSCALER_FSR1: want = fsr1(src_img, c.dst_w, c.dst_h, 0.8f); break;
            case NUE_UPSCALER_NIS: want = nis(src_img, c.dst_w, c.dst_h, 0.8f); break;
            case NUE_UPSCALER_SGSR1: want = sgsr1(src_img, c.dst_w, c.dst_h, 0.8f); break;
            default: break;
        }
        std::vector<uint8_t> out;
        const bgfx::TextureHandle in_tex = c.id == NUE_UPSCALER_CAS ? cas_src : src;
        if (!run_provider(g, c.id, in_tex, c.dst_w, c.dst_h, c.dst_w, c.dst_h, 0, 0, out)) continue;
        float worst = 0.0f;
        int bad = 0;
        for (int y = 0; y < c.dst_h; ++y)
            for (int x = 0; x < c.dst_w; ++x) {
                const uint8_t* p = &out[(size_t(y) * c.dst_w + x) * 4];
                const Rgb w = want.get(x, y);
                const float e = std::max(std::max(std::fabs(p[0] / 255.0f - w.r), std::fabs(p[1] / 255.0f - w.g)), std::fabs(p[2] / 255.0f - w.b));
                worst = std::max(worst, e);
                if (e > c.tolerance) ++bad;
            }
        std::printf("    %-22s %dx%d -> %dx%d: max error %.2f/255, %d pixels over %.0f/255\n", nue_upscaler_name(c.id), c.id == NUE_UPSCALER_CAS ? 32 : kSrcW,
                    c.id == NUE_UPSCALER_CAS ? 24 : kSrcH, c.dst_w, c.dst_h, double(worst * 255.0f), bad, double(c.tolerance * 255.0f));
        CHECK_EQ(bad, 0);
    }

    // destination rectangle: bilinear 32x24 at (8, 6) inside a 48x36 target; the bars keep the clear colour
    {
        std::vector<uint8_t> out;
        const int tw = 48, th = 36, ox = 8, oy = 6;
        if (run_provider(g, NUE_UPSCALER_BILINEAR, src, 32, 24, tw, th, ox, oy, out)) {
            const Image want = bilinear(src_img, 32, 24);
            int outside_changed = 0, inside_bad = 0;
            for (int y = 0; y < th; ++y)
                for (int x = 0; x < tw; ++x) {
                    const uint8_t* p = &out[(size_t(y) * tw + x) * 4];
                    const bool inside = x >= ox && x < ox + 32 && y >= oy && y < oy + 24;
                    if (!inside) {
                        if (p[0] != 0x10 || p[1] != 0x20 || p[2] != 0x30) ++outside_changed;
                    } else {
                        const Rgb w = want.get(x - ox, y - oy);
                        const float e = std::max(std::max(std::fabs(p[0] / 255.0f - w.r), std::fabs(p[1] / 255.0f - w.g)), std::fabs(p[2] / 255.0f - w.b));
                        if (e > 2.0f / 255.0f) ++inside_bad;
                    }
                }
            std::printf("    destination rectangle: %d bar pixels changed, %d inside pixels off\n", outside_changed, inside_bad);
            CHECK_EQ(outside_changed, 0);
            CHECK_EQ(inside_bad, 0);
        }
    }

    // the colour's real size differs from the handle's render size (a game at its own resolution): 20x15 into 32x24 on a handle that computed 16x12
    {
        const std::vector<uint8_t> big_px = make_source(20, 15);
        const Image big_img = to_image(big_px, 20, 15);
        bgfx::TextureHandle big = bgfx::createTexture2D(20, 15, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
                                                        bgfx::copy(big_px.data(), uint32_t(big_px.size())));
        for (nue_upscaler id : {NUE_UPSCALER_BILINEAR, NUE_UPSCALER_FSR1}) {
            std::vector<uint8_t> out;
            if (!run_provider(g, id, big, 32, 24, 32, 24, 0, 0, out, 20, 15)) continue;
            const Image want = id == NUE_UPSCALER_BILINEAR ? bilinear(big_img, 32, 24) : fsr1(big_img, 32, 24, 0.8f);
            float worst = 0.0f;
            for (int y = 0; y < 24; ++y)
                for (int x = 0; x < 32; ++x) {
                    const uint8_t* p = &out[(size_t(y) * 32 + x) * 4];
                    const Rgb w = want.get(x, y);
                    worst = std::max(worst, std::max(std::max(std::fabs(p[0] / 255.0f - w.r), std::fabs(p[1] / 255.0f - w.g)), std::fabs(p[2] / 255.0f - w.b)));
                }
            std::printf("    %-22s colour 20x15 given -> 32x24: max error %.2f/255\n", nue_upscaler_name(id), double(worst * 255.0f));
            CHECK(worst <= 2.0f / 255.0f);
        }
        // CAS only sharpens: a colour that is not the output size is refused
        nue_upscale_desc d;
        NUE_STRUCT_INIT(&d);
        d.upscaler = NUE_UPSCALER_CAS;
        d.quality = NUE_UPSCALE_QUALITY;
        d.output_width = 32;
        d.output_height = 24;
        nue_upscale up = nullptr;
        CHECK_EQ(nue_upscale_create(g, &d, &up), NUE_OK);
        nue_upscale_inputs in;
        NUE_STRUCT_INIT(&in);
        in.color = big.idx;
        in.depth = in.motion = in.exposure = in.reactive = NUE_UPSCALE_NO_TEXTURE;
        in.output = NUE_UPSCALE_OUTPUT_BACKBUFFER;
        in.color_width = 20;
        in.color_height = 15;
        CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_ERR_INVALID_ARGUMENT);
        nue_upscale_destroy(up);
        bgfx::destroy(big);
    }

    bgfx::destroy(cas_src);
    bgfx::destroy(src);
    present_frames(g, 2);
    const float sgsr_ms = sgsr1_phone_gpu_ms(g);
    std::printf("    SGSR 1 1920x864 -> 2400x1080: GPU time of its view (nue_upscale_get_stats gpu_ms, median of 32) %.3f ms\n", double(sgsr_ms));
    CHECK(sgsr_ms >= 0.0f);   // 0 = bgfx reported no per-view time for this renderer
    nue_gfx_destroy(g);
}

}  // namespace

TEST_CASE(spatial_upscalers_match_the_cpu_reference_on_the_gpu) {
    nue_test::Engine e;
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    run_on(NUE_RENDERER_VULKAN);
}

TEST_MAIN_BEGIN
    RUN(spatial_upscalers_match_the_cpu_reference_on_the_gpu);
TEST_MAIN_END
