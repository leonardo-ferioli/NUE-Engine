// Upscaling API (include/nue/upscale.h): provider registry, quality factors, render size, jitter, input validation, lifetime. Fake providers, a NOOP gfx: no GPU.
#include "test_env.h"
#include "nue_test.h"

#include "internal/upscale_provider.h"

#include <cmath>
#include <cstring>
#include <vector>

using nue_test::Engine;

namespace {

int g_dispatches = 0, g_destroyed = 0, g_configured = 0;
nue_upscale_inputs g_last;

void fill(nue_upscaler_info* i, uint32_t caps, nue_framegen_mode fg, bool available, const char* reason, const char* version) {
    i->caps = caps;
    i->renderers = 0xFFFFFFFFu;
    i->max_framegen = fg;
    i->available = available ? NUE_TRUE : NUE_FALSE;
    std::snprintf(i->reason, sizeof(i->reason), "%s", reason);
    std::snprintf(i->version, sizeof(i->version), "%s", version);
}
void probe_spatial(nue_gfx, nue_upscaler_info* i) { fill(i, NUE_UPSCALE_CAP_SPATIAL, NUE_FRAMEGEN_OFF, true, "", ""); }
void probe_temporal(nue_gfx, nue_upscaler_info* i) {
    fill(i, NUE_UPSCALE_CAP_TEMPORAL | NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER | NUE_UPSCALE_CAP_ML | NUE_UPSCALE_CAP_FRAME_GEN,
         NUE_FRAMEGEN_X4, true, "", "3.5");
}
void probe_missing(nue_gfx, nue_upscaler_info* i) { fill(i, NUE_UPSCALE_CAP_TEMPORAL, NUE_FRAMEGEN_OFF, false, "module not installed", ""); }
nue_result create_ok(nue_gfx, const nue_upscale_desc*, int32_t, int32_t, void** impl) { *impl = &g_dispatches; return NUE_OK; }
void destroy_count(void*) { ++g_destroyed; }
nue_result configure_count(void*, const nue_upscale_desc*, int32_t, int32_t) { ++g_configured; return NUE_OK; }
nue_result dispatch_count(void*, const nue_upscale_inputs* in) { ++g_dispatches; g_last = *in; return NUE_OK; }

const nue_upscaler_ops kSpatial = {sizeof(nue_upscaler_ops), NUE_UPSCALER_FSR1, "FSR 1", probe_spatial, create_ok, destroy_count, configure_count, dispatch_count, nullptr, nullptr};
const nue_upscaler_ops kTemporal = {sizeof(nue_upscaler_ops), NUE_UPSCALER_DLSS, "DLSS", probe_temporal, create_ok, destroy_count, configure_count, dispatch_count, nullptr, nullptr};
const nue_upscaler_ops kMissing = {sizeof(nue_upscaler_ops), NUE_UPSCALER_XESS, "XeSS", probe_missing, create_ok, destroy_count, configure_count, dispatch_count, nullptr, nullptr};

struct Scene {
    Engine e;
    nue_gfx gfx = nullptr;
    Scene() {
        nue_internal_reset_upscalers();
        g_dispatches = g_destroyed = g_configured = 0;
        nue_gfx_desc gd;
        NUE_STRUCT_INIT(&gd);
        gd.renderer = NUE_RENDERER_NOOP;
        nue_gfx_create(&gd, &gfx);
    }
    ~Scene() { if (gfx) nue_gfx_destroy(gfx); nue_internal_reset_upscalers(); }
};

nue_upscale_desc desc_for(nue_upscaler u, nue_upscale_quality q, int32_t w = 3840, int32_t h = 2160) {
    nue_upscale_desc d;
    NUE_STRUCT_INIT(&d);
    d.upscaler = u; d.quality = q; d.output_width = w; d.output_height = h;
    return d;
}

nue_upscale_inputs inputs_all() {
    nue_upscale_inputs in;
    NUE_STRUCT_INIT(&in);
    in.color = 1; in.depth = 2; in.motion = 3; in.output = 5;
    in.exposure = NUE_UPSCALE_NO_TEXTURE; in.reactive = NUE_UPSCALE_NO_TEXTURE;
    return in;
}

}  // namespace

// Must run before any Scene: a Scene resets the registry to NONE only. Checks what src/upscale registers inside libnue: on a NOOP gfx (no renderer) the providers of the
// module are listed but unavailable, and AUTO ends on NONE.
TEST_CASE(the_upscale_module_registers_its_providers_and_none_runs_on_a_noop_gfx) {
    Engine e;
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = NUE_RENDERER_NOOP;
    nue_gfx gfx = nullptr;
    CHECK_EQ(nue_gfx_create(&gd, &gfx), NUE_OK);
    nue_upscaler_info infos[16];
    for (auto& i : infos) NUE_STRUCT_INIT(&i);
    uint32_t n = 0;
    CHECK_EQ(nue_upscale_list(gfx, infos, 16, &n), NUE_OK);
    CHECK(n >= 2);
    CHECK_EQ(infos[0].id, NUE_UPSCALER_NONE);
    bool bilinear = false;
    for (uint32_t i = 0; i < n && i < 16; ++i) {
        if (infos[i].id != NUE_UPSCALER_BILINEAR) continue;
        bilinear = true;
        CHECK(!infos[i].available);
        CHECK((infos[i].caps & NUE_UPSCALE_CAP_SPATIAL) != 0);
        CHECK(infos[i].reason[0] != 0);
    }
    CHECK(bilinear);
    nue_upscale up = nullptr;
    nue_upscale_desc d = desc_for(NUE_UPSCALER_BILINEAR, NUE_UPSCALE_QUALITY);
    CHECK_EQ(nue_upscale_create(gfx, &d, &up), NUE_ERR_UNSUPPORTED);   // honest: it cannot run yet
    d = desc_for(NUE_UPSCALER_AUTO, NUE_UPSCALE_QUALITY);
    CHECK_EQ(nue_upscale_create(gfx, &d, &up), NUE_OK);   // AUTO skips what is unavailable and ends on NONE
    nue_upscaler_info chosen;
    NUE_STRUCT_INIT(&chosen);
    nue_upscale_get_info(up, &chosen);
    CHECK_EQ(chosen.id, NUE_UPSCALER_NONE);
    nue_upscale_destroy(up);
    nue_gfx_destroy(gfx);
}

TEST_CASE(list_starts_with_none_and_reports_why_a_provider_is_unavailable) {
    Scene s;
    CHECK_EQ(nue_internal_register_upscaler(&kSpatial), NUE_OK);
    CHECK_EQ(nue_internal_register_upscaler(&kMissing), NUE_OK);
    CHECK_EQ(nue_internal_register_upscaler(&kSpatial), NUE_ERR_ALREADY_EXISTS);
    nue_upscaler_info infos[8];
    for (auto& i : infos) NUE_STRUCT_INIT(&i);
    uint32_t n = 0;
    CHECK_EQ(nue_upscale_list(s.gfx, infos, 8, &n), NUE_OK);
    CHECK_EQ(n, 3u);
    CHECK_EQ(infos[0].id, NUE_UPSCALER_NONE);
    CHECK(infos[0].available);
    CHECK_EQ(infos[1].id, NUE_UPSCALER_FSR1);
    CHECK_STR(infos[1].name, "FSR 1");
    CHECK_EQ(infos[2].id, NUE_UPSCALER_XESS);
    CHECK(!infos[2].available);
    CHECK_STR(infos[2].reason, "module not installed");
    CHECK_STR(nue_upscaler_name(NUE_UPSCALER_DLSS), "DLSS");
}

TEST_CASE(quality_modes_give_the_render_size) {
    Scene s;
    nue_internal_register_upscaler(&kSpatial);
    nue_upscale up = nullptr;
    nue_upscale_desc d = desc_for(NUE_UPSCALER_FSR1, NUE_UPSCALE_QUALITY);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);
    int32_t w = 0, h = 0;
    nue_upscale_get_render_size(up, &w, &h);
    CHECK_EQ(w, 2560); CHECK_EQ(h, 1440);
    CHECK_EQ(nue_upscale_set_quality(up, NUE_UPSCALE_PERFORMANCE, 0), NUE_OK);
    nue_upscale_get_render_size(up, &w, &h);
    CHECK_EQ(w, 1920); CHECK_EQ(h, 1080);
    nue_upscale_set_quality(up, NUE_UPSCALE_ULTRA_PERFORMANCE, 0);
    nue_upscale_get_render_size(up, &w, &h);
    CHECK_EQ(w, 1280); CHECK_EQ(h, 720);
    nue_upscale_set_quality(up, NUE_UPSCALE_NATIVE_AA, 0);
    nue_upscale_get_render_size(up, &w, &h);
    CHECK_EQ(w, 3840); CHECK_EQ(h, 2160);
    nue_upscale_set_quality(up, NUE_UPSCALE_CUSTOM, 2.5f);
    nue_upscale_get_render_size(up, &w, &h);
    CHECK_EQ(w, 1536); CHECK_EQ(h, 864);
    CHECK_EQ(nue_upscale_set_quality(up, NUE_UPSCALE_CUSTOM, 2.5f), NUE_OK_NOOP);
    CHECK_EQ(nue_upscale_set_output_size(up, 1920, 1080), NUE_OK);
    nue_upscale_get_render_size(up, &w, &h);
    CHECK_EQ(w, 768); CHECK_EQ(h, 432);
    CHECK(g_configured >= 4);   // the provider heard about every change
    CHECK_NEAR(nue_upscale_quality_scale(NUE_UPSCALE_CUSTOM, 9.0f), 4.0, 1e-6);   // clamped
    nue_upscale_destroy(up);
    CHECK_EQ(g_destroyed, 1);
    nue_upscale_destroy(up);   // stale handle: ignored
    CHECK_EQ(g_destroyed, 1);

    // NONE never scales, whatever the mode
    nue_upscale none = nullptr;
    d = desc_for(NUE_UPSCALER_NONE, NUE_UPSCALE_PERFORMANCE);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &none), NUE_OK);
    nue_upscale_get_render_size(none, &w, &h);
    CHECK_EQ(w, 3840); CHECK_EQ(h, 2160);
    nue_upscale_destroy(none);
}

TEST_CASE(create_checks_availability_inputs_and_frame_generation) {
    Scene s;
    nue_internal_register_upscaler(&kSpatial);
    nue_internal_register_upscaler(&kTemporal);
    nue_internal_register_upscaler(&kMissing);
    nue_upscale up = nullptr;
    nue_upscale_desc d = desc_for(NUE_UPSCALER_XESS, NUE_UPSCALE_QUALITY);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_ERR_UNSUPPORTED);
    CHECK(std::strstr(nue_get_last_error_message(), "module not installed") != nullptr);
    CHECK(up == nullptr);

    d = desc_for(NUE_UPSCALER_DLSS, NUE_UPSCALE_QUALITY);   // needs depth, motion, jitter; the app provides nothing
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_ERR_INVALID_ARGUMENT);
    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER;
    d.framegen = NUE_FRAMEGEN_X4;
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);
    nue_upscaler_info info;
    NUE_STRUCT_INIT(&info);
    CHECK_EQ(nue_upscale_get_info(up, &info), NUE_OK);
    CHECK_EQ(info.id, NUE_UPSCALER_DLSS);
    CHECK_STR(info.version, "3.5");
    CHECK_EQ(nue_upscale_set_framegen(up, NUE_FRAMEGEN_X2), NUE_OK);
    nue_upscale_destroy(up);

    d = desc_for(NUE_UPSCALER_FSR1, NUE_UPSCALE_QUALITY);
    d.framegen = NUE_FRAMEGEN_X2;   // a spatial provider has none
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_ERR_UNSUPPORTED);
    d = desc_for(NUE_UPSCALER_FSR3, NUE_UPSCALE_QUALITY);   // never registered
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_ERR_UNSUPPORTED);
    d = desc_for(NUE_UPSCALER_FSR1, NUE_UPSCALE_QUALITY, 0, 0);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_ERR_INVALID_ARGUMENT);
}

TEST_CASE(auto_picks_the_strongest_provider_the_app_can_feed) {
    Scene s;
    nue_upscale up = nullptr;
    nue_upscaler_info info;
    nue_upscale_desc d = desc_for(NUE_UPSCALER_AUTO, NUE_UPSCALE_BALANCED);

    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);   // nothing registered: NONE
    NUE_STRUCT_INIT(&info);
    nue_upscale_get_info(up, &info);
    CHECK_EQ(info.id, NUE_UPSCALER_NONE);
    nue_upscale_destroy(up);

    nue_internal_register_upscaler(&kSpatial);
    nue_internal_register_upscaler(&kTemporal);
    nue_internal_register_upscaler(&kMissing);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);   // colour only: the spatial one
    nue_upscale_get_info(up, &info);
    CHECK_EQ(info.id, NUE_UPSCALER_FSR1);
    nue_upscale_destroy(up);

    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER | NUE_UPSCALE_CAP_NEEDS_EXPOSURE;
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);   // everything provided: DLSS, the unavailable XeSS is skipped
    nue_upscale_get_info(up, &info);
    CHECK_EQ(info.id, NUE_UPSCALER_DLSS);
    nue_upscale_destroy(up);
}

TEST_CASE(jitter_follows_the_ratio_and_spatial_providers_have_none) {
    Scene s;
    nue_internal_register_upscaler(&kSpatial);
    nue_internal_register_upscaler(&kTemporal);
    nue_upscale_desc d = desc_for(NUE_UPSCALER_DLSS, NUE_UPSCALE_QUALITY);
    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER;
    nue_upscale up = nullptr;
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);
    CHECK_EQ(nue_upscale_get_jitter_phase_count(up), 18u);   // 8 * 1.5^2
    float x = 9, y = 9, x2 = 9, y2 = 9;
    CHECK_EQ(nue_upscale_get_jitter(up, 0, &x, &y), NUE_OK);
    CHECK_NEAR(x, 0.0, 1e-6);                 // Halton(1, 2) - 0.5
    CHECK_NEAR(y, 1.0 / 3.0 - 0.5, 1e-6);     // Halton(1, 3) - 0.5
    nue_upscale_get_jitter(up, 1, &x2, &y2);
    CHECK(x2 != x || y2 != y);
    for (uint32_t f = 0; f < 40; ++f) { nue_upscale_get_jitter(up, f, &x, &y); CHECK(x > -0.5f && x < 0.5f && y > -0.5f && y < 0.5f); }
    nue_upscale_get_jitter(up, 18, &x2, &y2);   // wraps after the phase count
    nue_upscale_get_jitter(up, 0, &x, &y);
    CHECK_NEAR(x2, x, 1e-6); CHECK_NEAR(y2, y, 1e-6);
    nue_upscale_destroy(up);

    d = desc_for(NUE_UPSCALER_FSR1, NUE_UPSCALE_QUALITY);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);
    CHECK_EQ(nue_upscale_get_jitter_phase_count(up), 0u);
    CHECK_EQ(nue_upscale_get_jitter(up, 3, &x, &y), NUE_OK);
    CHECK_NEAR(x, 0.0, 1e-9); CHECK_NEAR(y, 0.0, 1e-9);
    nue_upscale_destroy(up);
}

TEST_CASE(dispatch_validates_inputs_counts_frames_and_reaches_the_provider) {
    Scene s;
    nue_internal_register_upscaler(&kTemporal);
    nue_upscale_desc d = desc_for(NUE_UPSCALER_DLSS, NUE_UPSCALE_QUALITY);
    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER;
    nue_upscale up = nullptr;
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);

    nue_upscale_inputs in = inputs_all();
    in.depth = NUE_UPSCALE_NO_TEXTURE;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_ERR_INVALID_ARGUMENT);
    CHECK(std::strstr(nue_get_last_error_message(), "depth") != nullptr);
    in = inputs_all();
    in.motion = NUE_UPSCALE_NO_TEXTURE;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_ERR_INVALID_ARGUMENT);
    in = inputs_all();
    in.output = NUE_UPSCALE_NO_TEXTURE;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_ERR_INVALID_ARGUMENT);
    CHECK_EQ(g_dispatches, 0);

    in = inputs_all();
    in.output = NUE_UPSCALE_OUTPUT_BACKBUFFER;   // straight into the backbuffer: a valid output
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    CHECK_EQ(g_last.output, NUE_UPSCALE_OUTPUT_BACKBUFFER);
    CHECK_EQ(g_dispatches, 1);
    g_dispatches = 0;

    // the destination rectangle (letterbox) reaches the provider; a negative corner is refused; a caller with the 0.1.9 struct (no output_x/y) sees 0, 0
    in = inputs_all();
    in.output_x = 140; in.output_y = 60;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    CHECK_EQ(g_last.output_x, 140); CHECK_EQ(g_last.output_y, 60);
    in.output_x = -1;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_ERR_INVALID_ARGUMENT);
    in = inputs_all();
    in.struct_size = uint32_t(offsetof(nue_upscale_inputs, reserved) + sizeof(in.reserved));   // old layout
    in.output_x = 7;   // beyond the declared size: must not be read
    g_last.output_x = 99;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    CHECK_EQ(g_last.output_x, 0); CHECK_EQ(g_last.output_y, 0);
    CHECK_EQ(g_last.struct_size, uint32_t(sizeof(nue_upscale_inputs)));
    g_dispatches = 0;

    in = inputs_all();
    in.jitter_x = 0.25f;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    CHECK_EQ(g_dispatches, 2);
    CHECK_EQ(g_last.depth, 2u);
    CHECK_NEAR(g_last.jitter_x, 0.25, 1e-9);
    nue_upscale_stats st;
    NUE_STRUCT_INIT(&st);
    CHECK_EQ(nue_upscale_get_stats(up, &st), NUE_OK);
    CHECK_EQ(st.frames_rendered, 5u);   // the backbuffer, letterbox and old-layout dispatches (the negative corner is refused before counting) and the two above
    nue_upscale_destroy(up);

    // NONE accepts anything and does nothing
    nue_upscale none = nullptr;
    d = desc_for(NUE_UPSCALER_NONE, NUE_UPSCALE_QUALITY);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &none), NUE_OK);
    nue_upscale_inputs bare;
    NUE_STRUCT_INIT(&bare);
    CHECK_EQ(nue_upscale_dispatch(none, &bare), NUE_OK_NOOP);
    nue_upscale_destroy(none);
    CHECK_EQ(nue_upscale_dispatch(none, &bare), NUE_ERR_INVALID_HANDLE);
}

TEST_CASE(colour_size_override_spatial_any_temporal_exact) {
    Scene s;
    nue_internal_register_upscaler(&kSpatial);
    nue_internal_register_upscaler(&kTemporal);
    nue_upscale up = nullptr;
    nue_upscale_desc d = desc_for(NUE_UPSCALER_FSR1, NUE_UPSCALE_QUALITY);   // render size 2560x1440
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);
    nue_upscale_inputs in = inputs_all();
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    CHECK_EQ(g_last.color_width, 0); CHECK_EQ(g_last.color_height, 0);   // 0, 0 = the handle's render size
    in.color_width = 1281; in.color_height = 721;                         // the game picked its own resolution
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    CHECK_EQ(g_last.color_width, 1281); CHECK_EQ(g_last.color_height, 721);
    in.color_width = -1;
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_ERR_INVALID_ARGUMENT);
    nue_upscale_destroy(up);

    d = desc_for(NUE_UPSCALER_DLSS, NUE_UPSCALE_QUALITY);
    d.provides = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER;
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &up), NUE_OK);
    in = inputs_all();
    in.color_width = 2560; in.color_height = 1440;                         // equal to the render size: fine
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_OK);
    in.color_width = 2561;                                                  // temporal: must match
    CHECK_EQ(nue_upscale_dispatch(up, &in), NUE_ERR_INVALID_ARGUMENT);
    CHECK(std::strstr(nue_get_last_error_message(), "render size") != nullptr);
    nue_upscale_destroy(up);
}

TEST_CASE(handles_die_with_their_gfx_context) {
    Scene s;
    nue_internal_register_upscaler(&kSpatial);
    nue_upscale_desc d = desc_for(NUE_UPSCALER_FSR1, NUE_UPSCALE_QUALITY);
    nue_upscale a = nullptr, b = nullptr;
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &a), NUE_OK);
    CHECK_EQ(nue_upscale_create(s.gfx, &d, &b), NUE_OK);
    nue_gfx_destroy(s.gfx);
    s.gfx = nullptr;
    CHECK_EQ(g_destroyed, 2);
    int32_t w, h;
    CHECK_EQ(nue_upscale_get_render_size(a, &w, &h), NUE_ERR_INVALID_HANDLE);
    CHECK_EQ(nue_upscale_get_render_size(b, &w, &h), NUE_ERR_INVALID_HANDLE);
    nue_upscale_destroy(a);   // already gone: no second provider destroy
    CHECK_EQ(g_destroyed, 2);
}

TEST_CASE(menu_keys_round_trip) {
    const nue_upscaler all[] = {NUE_UPSCALER_AUTO, NUE_UPSCALER_NONE, NUE_UPSCALER_BILINEAR, NUE_UPSCALER_BICUBIC, NUE_UPSCALER_LANCZOS, NUE_UPSCALER_CAS, NUE_UPSCALER_FSR1,
                                NUE_UPSCALER_NIS, NUE_UPSCALER_FSR2, NUE_UPSCALER_FSR3, NUE_UPSCALER_FSR4, NUE_UPSCALER_XESS, NUE_UPSCALER_DLSS,
                                NUE_UPSCALER_ARM_ASR, NUE_UPSCALER_METALFX_SPATIAL, NUE_UPSCALER_METALFX_TEMPORAL,
                                NUE_UPSCALER_SGSR1, NUE_UPSCALER_SGSR2, NUE_UPSCALER_ANF};
    for (nue_upscaler u : all) CHECK_EQ(nue_upscaler_from_key(nue_upscaler_key(u)), u);
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_FSR1), "fsr1");
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_DLSS), "dlss");
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_ARM_ASR), "arm_asr");
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_METALFX_SPATIAL), "metalfx_spatial");
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_METALFX_TEMPORAL), "metalfx_temporal");
    CHECK_STR(nue_upscaler_name(NUE_UPSCALER_ARM_ASR), "Arm ASR");
    CHECK_STR(nue_upscaler_name(NUE_UPSCALER_METALFX_SPATIAL), "MetalFX Spatial");
    CHECK_STR(nue_upscaler_name(NUE_UPSCALER_METALFX_TEMPORAL), "MetalFX Temporal");
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_SGSR1), "sgsr1");
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_SGSR2), "sgsr2");
    CHECK_STR(nue_upscaler_key(NUE_UPSCALER_ANF), "anf");
    CHECK_STR(nue_upscaler_name(NUE_UPSCALER_ANF), "Adreno Neural Fusion");
    CHECK_EQ(nue_upscaler_from_key("nonsense"), NUE_UPSCALER_AUTO);
    CHECK_EQ(nue_upscaler_from_key(nullptr), NUE_UPSCALER_AUTO);
    for (uint32_t q = 0; q <= NUE_UPSCALE_CUSTOM; ++q) CHECK_EQ(nue_upscale_quality_from_name(nue_upscale_quality_name(nue_upscale_quality(q))), nue_upscale_quality(q));
    CHECK_EQ(nue_upscale_quality_from_name("nonsense"), NUE_UPSCALE_QUALITY);
    for (uint32_t m = 0; m <= NUE_FRAMEGEN_X4; ++m) CHECK_EQ(nue_framegen_from_name(nue_framegen_name(nue_framegen_mode(m))), nue_framegen_mode(m));
    CHECK_STR(nue_framegen_name(NUE_FRAMEGEN_X2), "x2");
    CHECK_EQ(nue_framegen_from_name("nonsense"), NUE_FRAMEGEN_OFF);
}

TEST_CASE(settings_default_save_and_load) {
    Scene s;
    nue_upscale_settings st;
    NUE_STRUCT_INIT(&st);
    CHECK_EQ(nue_upscale_settings_load(&st), NUE_OK);   // nothing saved yet
    CHECK_EQ(st.upscaler, NUE_UPSCALER_AUTO);
    CHECK_EQ(st.quality, NUE_UPSCALE_QUALITY);
    CHECK_NEAR(st.custom_scale, 1.5, 1e-6);
    CHECK_NEAR(st.sharpness, 0.5, 1e-6);
    CHECK_EQ(st.framegen, NUE_FRAMEGEN_OFF);

    st.upscaler = NUE_UPSCALER_FSR1; st.quality = NUE_UPSCALE_CUSTOM; st.custom_scale = 2.25f; st.sharpness = 0.8f; st.framegen = NUE_FRAMEGEN_X2;
    CHECK_EQ(nue_upscale_settings_save(&st), NUE_OK);
    char key[32] = {0};
    size_t key_size = 0;
    nue_config_get_string("gfx.upscale.upscaler", "", key, sizeof(key), &key_size);
    CHECK_STR(key, "fsr1");
    nue_upscale_settings back;
    NUE_STRUCT_INIT(&back);
    CHECK_EQ(nue_upscale_settings_load(&back), NUE_OK);
    CHECK_EQ(back.upscaler, NUE_UPSCALER_FSR1);
    CHECK_EQ(back.quality, NUE_UPSCALE_CUSTOM);
    CHECK_NEAR(back.custom_scale, 2.25, 1e-6);
    CHECK_NEAR(back.sharpness, 0.8, 1e-6);
    CHECK_EQ(back.framegen, NUE_FRAMEGEN_X2);

    st.quality = nue_upscale_quality(NUE_UPSCALE_CUSTOM + 3);
    CHECK_EQ(nue_upscale_settings_save(&st), NUE_ERR_INVALID_ARGUMENT);
    st.quality = NUE_UPSCALE_QUALITY;
    st.upscaler = nue_upscaler(NUE_UPSCALER_PLUGIN_BASE + 1);
    CHECK_EQ(nue_upscale_settings_save(&st), NUE_ERR_INVALID_ARGUMENT);
    nue_config_remove("gfx.upscale.upscaler"); nue_config_remove("gfx.upscale.quality"); nue_config_remove("gfx.upscale.custom_scale");
    nue_config_remove("gfx.upscale.sharpness"); nue_config_remove("gfx.upscale.framegen");
}

TEST_CASE(create_from_settings_falls_back_to_what_this_device_has) {
    Scene s;
    nue_internal_register_upscaler(&kSpatial);   // this "device" has FSR1 only
    nue_upscale_settings st;
    NUE_STRUCT_INIT(&st);
    st.upscaler = NUE_UPSCALER_DLSS;   // saved on another machine
    st.quality = NUE_UPSCALE_BALANCED;
    st.framegen = NUE_FRAMEGEN_X2;
    nue_upscale up = nullptr;
    CHECK_EQ(nue_upscale_create_from_settings(s.gfx, &st, 1920, 1080, 0, 0, &up), NUE_OK);
    nue_upscaler_info info;
    NUE_STRUCT_INIT(&info);
    nue_upscale_get_info(up, &info);
    CHECK_EQ(info.id, NUE_UPSCALER_FSR1);          // the fallback is reported
    int32_t w, h;
    nue_upscale_get_render_size(up, &w, &h);
    CHECK_EQ(w, 1129); CHECK_EQ(h, 635);          // 1920 / 1.7, 1080 / 1.7
    nue_upscale_destroy(up);

    nue_upscale_settings fsr1;
    NUE_STRUCT_INIT(&fsr1);
    fsr1.upscaler = NUE_UPSCALER_FSR1;
    CHECK_EQ(nue_upscale_create_from_settings(s.gfx, &fsr1, 1920, 1080, 0, 0, &up), NUE_OK);   // available: kept
    nue_upscale_get_info(up, &info);
    CHECK_EQ(info.id, NUE_UPSCALER_FSR1);
    nue_upscale_destroy(up);

    nue_internal_reset_upscalers();   // nothing but NONE: still creates, frame generation lowered to what NONE has
    CHECK_EQ(nue_upscale_create_from_settings(s.gfx, &st, 1920, 1080, 0, 0, &up), NUE_OK);
    nue_upscale_get_info(up, &info);
    CHECK_EQ(info.id, NUE_UPSCALER_NONE);
    CHECK_EQ(nue_upscale_set_framegen(up, NUE_FRAMEGEN_OFF), NUE_OK_NOOP);   // it was already lowered to OFF
    nue_upscale_destroy(up);
}

TEST_MAIN_BEGIN
    RUN(the_upscale_module_registers_its_providers_and_none_runs_on_a_noop_gfx);
    RUN(menu_keys_round_trip);
    RUN(settings_default_save_and_load);
    RUN(create_from_settings_falls_back_to_what_this_device_has);
    RUN(list_starts_with_none_and_reports_why_a_provider_is_unavailable);
    RUN(quality_modes_give_the_render_size);
    RUN(create_checks_availability_inputs_and_frame_generation);
    RUN(auto_picks_the_strongest_provider_the_app_can_feed);
    RUN(jitter_follows_the_ratio_and_spatial_providers_have_none);
    RUN(dispatch_validates_inputs_counts_frames_and_reaches_the_provider);
    RUN(colour_size_override_spatial_any_temporal_exact);
    RUN(handles_die_with_their_gfx_context);
TEST_MAIN_END
