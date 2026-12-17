// The providers of src/upscale without a GPU: the CPU reference of every spatial filter (the math the shaders run, src/upscale/reference.h), the built-in
// provider table as nue_upscale_list shows it on a NOOP gfx, AUTO selection, and the provider entry points that need no device (quality factor, HDR check,
// dispatch without a live renderer). The real GPU comparison against this reference is the gfx-side test (it needs a renderer).
#include "test_env.h"
#include "nue_test.h"

#include "internal/upscale_provider.h"
#include "reference.h"

#include <cmath>
#include <cstring>
#include <vector>

using nue_test::Engine;
using namespace nueup::ref;

namespace {

Image constant(int w, int h, float r, float g, float b) {
    Image im(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) im.set(x, y, {r, g, b});
    return im;
}
Image ramp_x(int w, int h) {   // value = x / (w - 1) on every channel
    Image im(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float v = float(x) / float(w - 1);
            im.set(x, y, {v, v, v});
        }
    return im;
}
Image step_x(int w, int h, int at) {   // dark left of `at`, bright from `at`
    Image im(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float v = x < at ? 0.2f : 0.8f;
            im.set(x, y, {v, v, v});
        }
    return im;
}
Image checker(int w, int h) {
    Image im(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float v = ((x + y) & 1) ? 0.9f : 0.1f;
            im.set(x, y, {v, 0.5f * v, 1.0f - v});
        }
    return im;
}

float max_abs_diff(const Image& a, const Image& b) {
    float m = 0.0f;
    for (size_t i = 0; i < a.px.size(); ++i) m = std::max(m, std::fabs(a.px[i] - b.px[i]));
    return m;
}
bool all_in_range(const Image& a, float lo, float hi) {   // RGB (alpha is always 1)
    for (size_t i = 0; i < a.px.size(); ++i)
        if (i % 4 != 3 && !(a.px[i] >= lo && a.px[i] <= hi)) return false;   // also false for NaN
    return true;
}
bool all_equal_to(const Image& a, Rgb c, float eps) {
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x) {
            const Rgb v = a.get(x, y);
            if (std::fabs(v.r - c.r) > eps || std::fabs(v.g - c.g) > eps || std::fabs(v.b - c.b) > eps) return false;
        }
    return true;
}

const nue_upscaler_ops* builtin(nue_upscaler id) {
    uint32_t n = 0;
    const nue_upscaler_ops* const* t = nue_upscale_builtin_providers(&n);
    for (uint32_t i = 0; i < n; ++i)
        if (t[i]->id == id) return t[i];
    return nullptr;
}

nue_upscale_desc desc_for(nue_upscaler u, nue_upscale_quality q, int32_t w = 1920, int32_t h = 1080) {
    nue_upscale_desc d;
    NUE_STRUCT_INIT(&d);
    d.upscaler = u;
    d.quality = q;
    d.output_width = w;
    d.output_height = h;
    return d;
}

}  // namespace

// ---- CPU reference: the pixels the shaders must produce

TEST_CASE(bilinear_matches_hand_computed_pixels) {
    Image s(2, 1);
    s.set(0, 0, {0.0f, 0.0f, 0.0f});
    s.set(1, 0, {1.0f, 1.0f, 1.0f});
    const Image d = bilinear(s, 4, 1);   // source positions -0.25, 0.25, 0.75, 1.25 (clamped at the edges)
    CHECK_NEAR(d.get(0, 0).r, 0.0f, 1e-6f);
    CHECK_NEAR(d.get(1, 0).r, 0.25f, 1e-6f);
    CHECK_NEAR(d.get(2, 0).r, 0.75f, 1e-6f);
    CHECK_NEAR(d.get(3, 0).r, 1.0f, 1e-6f);
}

TEST_CASE(scalers_keep_a_flat_image_flat) {
    const Rgb c{0.3f, 0.6f, 0.9f};
    const Image s = constant(16, 12, c.r, c.g, c.b);
    for (int k = 0; k < 2; ++k) {
        const int dw = k ? 24 : 32, dh = k ? 18 : 24;   // 1.5x and 2x
        CHECK(all_equal_to(bilinear(s, dw, dh), c, 1e-5f));
        CHECK(all_equal_to(bicubic(s, dw, dh), c, 1e-5f));
        CHECK(all_equal_to(lanczos(s, dw, dh), c, 1e-5f));
        CHECK(all_equal_to(easu(s, dw, dh), c, 1e-5f));
        CHECK(all_equal_to(fsr1(s, dw, dh, 0.8f), c, 1e-5f));
        CHECK(all_equal_to(nis(s, dw, dh, 0.5f), c, 2e-3f));   // the NIS kernels sum to 1 within the 4-decimal rounding of NVIDIA's tables
        CHECK(all_equal_to(sgsr1(s, dw, dh, 1.0f), c, 1e-5f));  // no edge: SGSR 1 is its bilinear centre tap
    }
    CHECK(all_equal_to(cas(s, 1.0f), c, 1e-5f));
    CHECK(all_equal_to(rcas(s, 1.0f), c, 1e-5f));
}

TEST_CASE(interpolating_scalers_are_the_identity_at_1x) {
    const Image s = checker(9, 7);
    CHECK(max_abs_diff(bilinear(s, 9, 7), s) < 1e-6f);
    CHECK(max_abs_diff(bicubic(s, 9, 7), s) < 1e-6f);
    CHECK(max_abs_diff(lanczos(s, 9, 7), s) < 1e-5f);
}

TEST_CASE(catmull_rom_reproduces_a_linear_ramp_inside_the_image) {
    const Image s = ramp_x(16, 4);
    const Image b = bicubic(s, 32, 8);
    const Image l = bilinear(s, 32, 8);
    for (int x = 4; x < 28; ++x) CHECK_NEAR(b.get(x, 3).r, l.get(x, 3).r, 1e-5f);   // away from the clamped border both are the exact ramp
}

TEST_CASE(edge_scalers_do_not_ring_out_of_range) {
    const Image s = step_x(16, 8, 8);
    for (const Image& d : {bilinear(s, 32, 16), bicubic(s, 32, 16), lanczos(s, 32, 16), easu(s, 32, 16), fsr1(s, 32, 16, 1.0f), nis(s, 32, 16, 1.0f),
                           sgsr1(s, 32, 16, 1.0f)})
        CHECK(all_in_range(d, 0.0f, 1.0f));
    // EASU never leaves the range of the 2x2 texels around the sample: on a 0.2 / 0.8 step it stays inside [0.2, 0.8]
    CHECK(all_in_range(easu(s, 32, 16), 0.2f - 1e-6f, 0.8f + 1e-6f));
    // bicubic and lanczos overshoot a hard step (that is their nature) but stay inside the clamp
    const Image b = bicubic(s, 32, 16);
    float lo = 1.0f;
    for (int x = 0; x < 32; ++x) lo = std::min(lo, b.get(x, 4).r);
    CHECK(lo < 0.2f);
}

TEST_CASE(sharpeners_raise_edge_contrast_and_leave_flat_areas) {
    const Image s = bilinear(step_x(8, 8, 4), 16, 16);   // a soft edge
    const Image c = cas(s, 1.0f), r = rcas(s, 1.0f);
    // the dark side right before the ramp gets darker, the bright side after it brighter
    CHECK(c.get(6, 8).r < s.get(6, 8).r);
    CHECK(c.get(9, 8).r > s.get(9, 8).r);
    CHECK(r.get(6, 8).r < s.get(6, 8).r);
    CHECK(r.get(9, 8).r > s.get(9, 8).r);
    CHECK(all_in_range(c, 0.0f, 1.0f));
    CHECK(all_in_range(r, 0.0f, 1.0f));
    // far from the edge nothing changes
    CHECK_NEAR(c.get(1, 8).r, s.get(1, 8).r, 1e-6f);
    CHECK_NEAR(r.get(14, 8).r, s.get(14, 8).r, 1e-6f);
    // less sharpness, less change (RCAS strength halves per stop)
    const Image soft = rcas(s, rcas_strength_from_sharpness(0.0f));
    CHECK(std::fabs(soft.get(6, 8).r - s.get(6, 8).r) < std::fabs(r.get(6, 8).r - s.get(6, 8).r));
    CHECK_NEAR(rcas_strength_from_sharpness(1.0f), 1.0f, 1e-6f);
    CHECK_NEAR(rcas_strength_from_sharpness(0.0f), 0.25f, 1e-6f);
}

TEST_CASE(nis_tables_and_config_are_nvidias) {
    for (int p = 0; p < nueup::kNisPhaseCount; ++p) {
        float s = 0.0f, u = 0.0f;
        for (int i = 0; i < nueup::kNisFilterSize; ++i) {
            s += nueup::kNisCoefScale[p][i];
            u += nueup::kNisCoefUsm[p][i];
        }
        CHECK_NEAR(s, 1.0f, 2e-3f);   // scaler kernels interpolate
        CHECK_NEAR(u, 0.0f, 2e-3f);   // unsharp-mask kernels have no DC
    }
    CHECK_NEAR(nueup::kNisCoefScale[0][2], 1.0f, 1e-6f);
    CHECK_NEAR(nueup::kNisCoefScale[32][2], 0.6113f, 1e-6f);   // half phase: symmetric
    CHECK_NEAR(nueup::kNisCoefScale[32][3], 0.6113f, 1e-6f);
    const NisConfig c = nis_config(0.5f);   // NVScalerUpdateConfig, SDR, slider 0
    CHECK_NEAR(c.detectRatio, 2.201171875f, 1e-6f);
    CHECK_NEAR(c.detectThres, 0.0625f, 1e-6f);
    CHECK_NEAR(c.ratioNorm, 0.125f, 1e-6f);
    CHECK_NEAR(c.sharpStrengthMin, 0.4f, 1e-6f);
    CHECK_NEAR(c.sharpStrengthScale, 1.2f, 1e-5f);
    CHECK_NEAR(c.sharpLimitMin, 0.14f, 1e-6f);
    CHECK_NEAR(c.sharpLimitScale, 0.36f, 1e-5f);
    CHECK_NEAR(c.eps, 1.0f / 255.0f, 1e-7f);
}

TEST_CASE(nis_follows_a_diagonal_edge_and_sharpens) {
    Image s(16, 16);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            const float v = x > y ? 0.8f : 0.2f;
            s.set(x, y, {v, v, v});
        }
    const Image n = nis(s, 32, 32, 1.0f), b = bilinear(s, 32, 32);
    CHECK(all_in_range(n, 0.0f, 1.0f));
    // across the diagonal NIS is at least as steep as bilinear: on the row through the middle, count the pixels caught half-way (0.3..0.7)
    auto transition = [](const Image& im) {
        int n = 0;
        for (int x = 0; x < im.w; ++x) n += (im.get(x, 16).r > 0.3f && im.get(x, 16).r < 0.7f) ? 1 : 0;
        return n;
    };
    std::printf("  half-way pixels on row 16: nis %d, bilinear %d\n", transition(n), transition(b));
    CHECK(transition(n) <= transition(b));
    CHECK(transition(n) >= 1);
}

TEST_CASE(sgsr1_sharpens_an_edge_and_stays_in_the_neighbourhood) {
    const Image s = bilinear(step_x(8, 8, 4), 16, 8);   // a soft edge
    const Image b = bilinear(s, 32, 16), q = sgsr1(s, 32, 16, 1.0f), soft = sgsr1(s, 32, 16, 0.0f);
    // SGSR 1 only changes pixels whose 2x2 neighbourhood has an edge (edge vote > 8/255): far from the edge it is bilinear
    CHECK_NEAR(q.get(2, 8).r, b.get(2, 8).r, 1e-6f);
    CHECK_NEAR(q.get(29, 8).r, b.get(29, 8).r, 1e-6f);
    // across the edge it is steeper than bilinear (more with edge sharpness 2 than 1), and stays inside the range of the source (clamp to min4 / max4)
    auto steepest = [](const Image& im) {
        float m = 0.0f;
        for (int x = 1; x < im.w; ++x) m = std::max(m, im.get(x, 8).r - im.get(x - 1, 8).r);
        return m;
    };
    std::printf("  steepest step across the edge: sgsr1 %.4f (edge sharpness 1: %.4f), bilinear %.4f\n", steepest(q), steepest(soft), steepest(b));
    CHECK(steepest(q) > steepest(b));
    CHECK(steepest(q) >= steepest(soft));
    // a scene with detail near the render resolution (periods 5 and 9 output pixels), 2x: closer to the scene sampled at the output resolution than bilinear
    for (float period : {5.0f, 9.0f}) {
        auto scene = [&](float x, float y) { return 0.5f + 0.4f * std::sin(6.2831853f * x / period) * std::cos(6.2831853f * y / (period + 1.0f)); };
        Image lo(64, 48), hi(128, 96);
        for (int y = 0; y < 48; ++y)
            for (int x = 0; x < 64; ++x) {
                const float v = scene((float(x) + 0.5f) * 2.0f, (float(y) + 0.5f) * 2.0f);
                lo.set(x, y, {v, v, v});
            }
        for (int y = 0; y < 96; ++y)
            for (int x = 0; x < 128; ++x) {
                const float v = scene(float(x) + 0.5f, float(y) + 0.5f);
                hi.set(x, y, {v, v, v});
            }
        auto err = [&](const Image& im) {
            double e = 0.0;
            int n = 0;
            for (int y = 8; y < 88; ++y)
                for (int x = 8; x < 120; ++x) {
                    e += std::fabs(im.get(x, y).r - hi.get(x, y).r);
                    ++n;
                }
            return float(e / n);
        };
        const float eb = err(bilinear(lo, 128, 96)), eq = err(sgsr1(lo, 128, 96, 1.0f));
        std::printf("  period %.0f: mean error bilinear %.4f, sgsr1 %.4f\n", double(period), double(eb), double(eq));
        CHECK(eq < eb);
    }
}

// ---- the built-in providers in libnue

TEST_CASE(builtin_table_has_every_spatial_provider_and_the_vendor_probes) {
    uint32_t n = 0;
    const nue_upscaler_ops* const* t = nue_upscale_builtin_providers(&n);
    CHECK(t != nullptr);
    CHECK_EQ(n, 16u);
    const nue_upscaler want[] = {NUE_UPSCALER_BILINEAR, NUE_UPSCALER_BICUBIC, NUE_UPSCALER_LANCZOS, NUE_UPSCALER_CAS,  NUE_UPSCALER_FSR1,
                                 NUE_UPSCALER_NIS,      NUE_UPSCALER_FSR2,    NUE_UPSCALER_FSR3,    NUE_UPSCALER_XESS, NUE_UPSCALER_DLSS,
                                 NUE_UPSCALER_SGSR1,    NUE_UPSCALER_SGSR2,   NUE_UPSCALER_ARM_ASR, NUE_UPSCALER_ANF,  NUE_UPSCALER_METALFX_SPATIAL,
                                 NUE_UPSCALER_METALFX_TEMPORAL};
    for (nue_upscaler id : want) {
        const nue_upscaler_ops* o = builtin(id);
        CHECK(o != nullptr);
        if (!o) continue;
        CHECK(o->struct_size == sizeof(nue_upscaler_ops));
        CHECK(o->probe && o->create && o->dispatch && o->name);
    }
}

TEST_CASE(list_on_a_noop_gfx_shows_all_unavailable_with_reasons) {
    Engine e;
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = NUE_RENDERER_NOOP;
    nue_gfx gfx = nullptr;
    CHECK_EQ(nue_gfx_create(&gd, &gfx), NUE_OK);
    nue_upscaler_info infos[32];
    for (auto& i : infos) NUE_STRUCT_INIT(&i);
    uint32_t n = 0;
    CHECK_EQ(nue_upscale_list(gfx, infos, 32, &n), NUE_OK);
    CHECK_EQ(n, 17u);   // NONE + 16
    CHECK_EQ(infos[0].id, NUE_UPSCALER_NONE);
    CHECK(infos[0].available);
    int spatial = 0, temporal = 0;
    for (uint32_t i = 1; i < n && i < 32; ++i) {
        const nue_upscaler_info& in = infos[i];
        CHECK(!in.available);          // a NOOP renderer draws nothing
        CHECK(in.reason[0] != 0);
        if (in.caps & NUE_UPSCALE_CAP_SPATIAL) {
            ++spatial;
            CHECK((in.caps & (NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER)) == 0);
            CHECK((in.renderers & (1u << NUE_RENDERER_NOOP)) == 0);
            if (in.id != NUE_UPSCALER_METALFX_SPATIAL) CHECK((in.renderers & (1u << NUE_RENDERER_D3D11)) != 0);   // MetalFX: Metal only
        }
        if (in.caps & NUE_UPSCALE_CAP_TEMPORAL) {
            ++temporal;
            CHECK((in.caps & NUE_UPSCALE_CAP_NEEDS_DEPTH) && (in.caps & NUE_UPSCALE_CAP_NEEDS_MOTION) && (in.caps & NUE_UPSCALE_CAP_NEEDS_JITTER));
        }
        const bool sharp = in.id == NUE_UPSCALER_CAS || in.id == NUE_UPSCALER_FSR1 || in.id == NUE_UPSCALER_NIS || in.id == NUE_UPSCALER_SGSR1;
        if (in.caps & NUE_UPSCALE_CAP_SPATIAL) CHECK(((in.caps & NUE_UPSCALE_CAP_SHARPEN) != 0) == sharp);
        if (in.id == NUE_UPSCALER_FSR3) {   // frame generation is advertised (for the menu) although not available yet
            CHECK_EQ(in.max_framegen, NUE_FRAMEGEN_X2);
            CHECK((in.caps & NUE_UPSCALE_CAP_FRAME_GEN) != 0);
            CHECK(in.renderers == ((1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN)));
        } else {
            CHECK_EQ(in.max_framegen, NUE_FRAMEGEN_OFF);
        }
        CHECK(std::strlen(in.reason) < sizeof(in.reason) - 1);   // the menu shows it: never cut by the 96-byte field
        std::printf("  %-22s available=%d reason=%s\n", in.name, int(in.available), in.reason);
    }
    CHECK_EQ(spatial, 8);
    CHECK_EQ(temporal, 8);
    nue_gfx_destroy(gfx);
}

TEST_CASE(auto_falls_back_to_none_and_explicit_requests_say_why) {
    Engine e;
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = NUE_RENDERER_NOOP;
    nue_gfx gfx = nullptr;
    CHECK_EQ(nue_gfx_create(&gd, &gfx), NUE_OK);
    nue_upscale up = nullptr;
    nue_upscale_desc d = desc_for(NUE_UPSCALER_AUTO, NUE_UPSCALE_PERFORMANCE);
    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER | NUE_UPSCALE_CAP_NEEDS_EXPOSURE;
    CHECK_EQ(nue_upscale_create(gfx, &d, &up), NUE_OK);   // FSR2/3, DLSS and XeSS are not integrated, the spatial ones need a GPU: NONE
    nue_upscaler_info chosen;
    NUE_STRUCT_INIT(&chosen);
    CHECK_EQ(nue_upscale_get_info(up, &chosen), NUE_OK);
    CHECK_EQ(chosen.id, NUE_UPSCALER_NONE);
    nue_upscale_destroy(up);
    for (nue_upscaler id : {NUE_UPSCALER_BILINEAR, NUE_UPSCALER_FSR1, NUE_UPSCALER_NIS, NUE_UPSCALER_FSR2, NUE_UPSCALER_FSR3, NUE_UPSCALER_XESS, NUE_UPSCALER_DLSS,
                            NUE_UPSCALER_SGSR1, NUE_UPSCALER_SGSR2, NUE_UPSCALER_ARM_ASR, NUE_UPSCALER_ANF, NUE_UPSCALER_METALFX_SPATIAL, NUE_UPSCALER_METALFX_TEMPORAL}) {
        nue_upscale_desc x = desc_for(id, NUE_UPSCALE_QUALITY);
        x.provides = d.provides;
        up = nullptr;
        CHECK_EQ(nue_upscale_create(gfx, &x, &up), NUE_ERR_UNSUPPORTED);
        CHECK(up == nullptr);
    }
    nue_gfx_destroy(gfx);
}

TEST_CASE(provider_entry_points_without_a_device) {
    // quality factors refined by the providers
    const nue_upscaler_ops* nis = builtin(NUE_UPSCALER_NIS);
    const nue_upscaler_ops* cas = builtin(NUE_UPSCALER_CAS);
    const nue_upscaler_ops* fsr = builtin(NUE_UPSCALER_FSR1);
    CHECK(nis && cas && fsr);
    if (!nis || !cas || !fsr) return;
    CHECK(nis->quality_scale != nullptr);
    CHECK_NEAR(nis->quality_scale(NUE_UPSCALE_QUALITY, 0.0f), 1.5f, 1e-6f);
    CHECK_NEAR(nis->quality_scale(NUE_UPSCALE_ULTRA_PERFORMANCE, 0.0f), 2.0f, 1e-6f);   // NIS is defined up to 2x
    CHECK_NEAR(nis->quality_scale(NUE_UPSCALE_CUSTOM, 3.5f), 2.0f, 1e-6f);
    CHECK_NEAR(cas->quality_scale(NUE_UPSCALE_PERFORMANCE, 0.0f), 1.0f, 1e-6f);
    CHECK(fsr->quality_scale == nullptr);   // FSR 1 uses the shared table

    // HDR colour is refused by the providers that clamp to 0..1, accepted by the interpolating ones
    nue_upscale_desc d = desc_for(NUE_UPSCALER_FSR1, NUE_UPSCALE_QUALITY);
    d.flags = NUE_UPSCALE_HDR;
    void* impl = nullptr;
    CHECK_EQ(fsr->create(nullptr, &d, 1280, 720, &impl), NUE_ERR_UNSUPPORTED);
    CHECK(impl == nullptr);
    const nue_upscaler_ops* bic = builtin(NUE_UPSCALER_BICUBIC);
    d.upscaler = NUE_UPSCALER_BICUBIC;
    CHECK_EQ(bic->create(nullptr, &d, 1280, 720, &impl), NUE_OK);
    CHECK(impl != nullptr);

    // without a live renderer a dispatch draws nothing and says so; configure and stats work
    nue_upscale_inputs in;
    NUE_STRUCT_INIT(&in);
    in.color = 1;
    in.output = 2;
#if defined(NUE_HAS_GFX)
    CHECK_EQ(bic->dispatch(impl, &in), NUE_OK_NOOP);
#else
    CHECK_EQ(bic->dispatch(impl, &in), NUE_ERR_UNSUPPORTED);
#endif
    d.output_width = 2560;
    CHECK_EQ(bic->configure(impl, &d, 1707, 960), NUE_OK);
    nue_upscale_stats st;
    NUE_STRUCT_INIT(&st);
    CHECK_EQ(bic->stats(impl, &st), NUE_OK);
    CHECK_EQ(st.frames_rendered, 0u);
    bic->destroy(impl);

    // FSR 2 has HDR and inverted-depth permutations; motion vectors at the output size are refused (create and configure)
    const nue_upscaler_ops* fsr2 = builtin(NUE_UPSCALER_FSR2);
    d = desc_for(NUE_UPSCALER_FSR2, NUE_UPSCALE_QUALITY);
    d.flags = NUE_UPSCALE_HDR | NUE_UPSCALE_INVERTED_DEPTH | NUE_UPSCALE_INFINITE_FAR;
    impl = nullptr;
    CHECK_EQ(fsr2->create(nullptr, &d, 1280, 720, &impl), NUE_OK);
    CHECK(impl != nullptr);
    d.flags |= NUE_UPSCALE_LOW_RES_MOTION;
    CHECK_EQ(fsr2->configure(impl, &d, 1280, 720), NUE_ERR_UNSUPPORTED);
    fsr2->destroy(impl);
    impl = nullptr;
    CHECK_EQ(fsr2->create(nullptr, &d, 1280, 720, &impl), NUE_ERR_UNSUPPORTED);
    CHECK(impl == nullptr);
    nue_upscaler_info fi;
    NUE_STRUCT_INIT(&fi);
    fsr2->probe(nullptr, &fi);
    CHECK((fi.caps & NUE_UPSCALE_CAP_HDR) != 0);

    // Arm ASR: the same permutations and refusals as FSR 2 (it is derived from it), plus the minimum render size
    const nue_upscaler_ops* asr = builtin(NUE_UPSCALER_ARM_ASR);
    CHECK(asr != nullptr);
    if (asr) {
        d = desc_for(NUE_UPSCALER_ARM_ASR, NUE_UPSCALE_BALANCED);
        d.flags = NUE_UPSCALE_HDR | NUE_UPSCALE_INVERTED_DEPTH | NUE_UPSCALE_INFINITE_FAR;
        impl = nullptr;
        CHECK_EQ(asr->create(nullptr, &d, 1129, 635, &impl), NUE_OK);
        CHECK(impl != nullptr);
        CHECK_EQ(asr->configure(impl, &d, 40, 30), NUE_ERR_INVALID_ARGUMENT);   // below 64 pixels on the longest side
        d.flags |= NUE_UPSCALE_LOW_RES_MOTION;
        CHECK_EQ(asr->configure(impl, &d, 1129, 635), NUE_ERR_UNSUPPORTED);
#if defined(NUE_HAS_GFX)
        CHECK_EQ(asr->dispatch(impl, &in), NUE_OK_NOOP);   // no live renderer
#endif
        asr->destroy(impl);
        impl = nullptr;
        CHECK_EQ(asr->create(nullptr, &d, 1129, 635, &impl), NUE_ERR_UNSUPPORTED);
        CHECK(impl == nullptr);
        NUE_STRUCT_INIT(&fi);
        asr->probe(nullptr, &fi);
        CHECK((fi.caps & NUE_UPSCALE_CAP_HDR) != 0);
        CHECK((fi.caps & NUE_UPSCALE_CAP_SHARPEN) != 0);
        CHECK(!fi.available);
        CHECK(asr->quality_scale == nullptr);   // NUE's render scale (the shader preset follows the quality mode)
    }

    // the vendor providers refuse to create until they are integrated
    const nue_upscaler_ops* dlss = builtin(NUE_UPSCALER_DLSS);
    d = desc_for(NUE_UPSCALER_DLSS, NUE_UPSCALE_QUALITY);
    impl = nullptr;
    CHECK_EQ(dlss->create(nullptr, &d, 1280, 720, &impl), NUE_ERR_UNSUPPORTED);
}

TEST_MAIN_BEGIN
    RUN(bilinear_matches_hand_computed_pixels);
    RUN(scalers_keep_a_flat_image_flat);
    RUN(interpolating_scalers_are_the_identity_at_1x);
    RUN(catmull_rom_reproduces_a_linear_ramp_inside_the_image);
    RUN(edge_scalers_do_not_ring_out_of_range);
    RUN(sharpeners_raise_edge_contrast_and_leave_flat_areas);
    RUN(nis_tables_and_config_are_nvidias);
    RUN(nis_follows_a_diagonal_edge_and_sharpens);
    RUN(sgsr1_sharpens_an_edge_and_stays_in_the_neighbourhood);
    RUN(builtin_table_has_every_spatial_provider_and_the_vendor_probes);
    RUN(list_on_a_noop_gfx_shows_all_unavailable_with_reasons);
    RUN(auto_falls_back_to_none_and_explicit_requests_say_why);
    RUN(provider_entry_points_without_a_device);
TEST_MAIN_END
