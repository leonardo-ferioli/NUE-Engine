// Performance mode: quality levels of the processors, tier choice for a workload and the automatic governor.
#include "test_env.h"
#include "nue_test.h"

#include "nue/audio_perf.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static const double kPi = 3.14159265358979323846;

// ------------------------------------------------------------------------------------------------------------ quality levels

static double t60_of(const std::vector<float>& h, double rate) {
    std::vector<double> edc(h.size());
    double acc = 0;
    for (size_t i = h.size(); i-- > 0;) { acc += double(h[i]) * h[i]; edc[i] = acc; }
    double t5 = -1, t35 = -1;
    for (size_t i = 0; i < edc.size(); ++i) {
        const double db = 10.0 * std::log10(edc[i] / edc[0] + 1e-30);
        if (t5 < 0 && db <= -5.0) t5 = double(i) / rate;
        if (t35 < 0 && db <= -35.0) { t35 = double(i) / rate; break; }
    }
    return t5 < 0 || t35 < 0 ? -1.0 : 2.0 * (t35 - t5);
}

static std::vector<float> reverb_ir(nue_reverb r, size_t frames) {
    std::vector<float> buf(frames * 2, 0.0f);
    buf[0] = buf[1] = 1.0f;
    for (size_t o = 0; o < frames; o += 256) nue_reverb_process(r, &buf[o * 2], uint32_t(std::min<size_t>(256, frames - o)));
    std::vector<float> h(frames);
    for (size_t i = 0; i < frames; ++i) h[i] = buf[i * 2];
    return h;
}

TEST_CASE(reverb_levels_keep_the_decay_and_shrink_the_memory) {
    nue_reverb_params p;
    nue_reverb_params_default(&p);
    p.decay_time = 1.5f; p.decay_hf_ratio = 1.0f; p.gain = 1.0f; p.gain_hf = 1.0f; p.late_gain = 1.0f; p.reflections_gain = 0.0f;
    std::vector<float> full_ir;
    for (uint32_t q = 0; q <= 2; ++q) {
        nue_reverb r = nullptr;
        CHECK_EQ(nue_reverb_create_q(2, 0, 48000, q, &r), NUE_OK);
        nue_reverb_set_params(r, &p);
        auto h = reverb_ir(r, 48000 * 4);
        const double t60 = t60_of(h, 48000);
        std::printf("  quality %u: T60 %.2f s, memory %llu KiB\n", q, t60, (unsigned long long)(nue_reverb_memory_bytes(2, 48000, q) / 1024));
        CHECK(t60 > 1.5 * 0.9 && t60 < 1.5 * 1.1);                         // 4 lines still decay at the requested rate
        if (q == 0) full_ir = h;
        nue_reverb_destroy(r);
    }
    CHECK(nue_reverb_memory_bytes(2, 48000, 0) > nue_reverb_memory_bytes(2, 48000, 2));
    CHECK(nue_reverb_memory_bytes(2, 48000, 2) > nue_reverb_memory_bytes(2, 48000, 3));
    // BALANCED differs from FULL only by modulation and echo: with both off (the default) the output is identical
    nue_reverb b = nullptr, f = nullptr;
    CHECK_EQ(nue_reverb_create(2, 0, 48000, &f), NUE_OK);
    CHECK_EQ(nue_reverb_create(2, 0, 48000, &b), NUE_OK);
    nue_reverb_set_params(f, &p); nue_reverb_set_params(b, &p);
    nue_reverb_set_quality(b, NUE_QUALITY_BALANCED);
    CHECK(reverb_ir(f, 24000) == reverb_ir(b, 24000));
    // MINIMAL is silent, and going back up restores a clean reverb
    nue_reverb_set_quality(b, NUE_QUALITY_MINIMAL);
    std::vector<float> x(512 * 2, 0.5f);
    nue_reverb_process(b, x.data(), 512);
    for (float v : x) CHECK_EQ(v, 0.0f);
    nue_reverb_set_quality(b, NUE_QUALITY_FULL);
    std::vector<float> y(4800 * 2, 0.0f);
    y[0] = y[1] = 1.0f;
    nue_reverb_process(b, y.data(), 4800);
    double e = 0;
    for (float v : y) e += double(v) * v;
    CHECK(e > 0.0);
    nue_reverb_destroy(f); nue_reverb_destroy(b);
    // an instance created at LOW cannot be pushed above it (its memory was not allocated)
    nue_reverb low = nullptr;
    CHECK_EQ(nue_reverb_create_q(2, 0, 48000, NUE_QUALITY_LOW, &low), NUE_OK);
    nue_reverb_set_quality(low, NUE_QUALITY_FULL);
    CHECK_EQ(nue_reverb_get_quality(low), uint32_t(NUE_QUALITY_LOW));
    nue_reverb_destroy(low);
    CHECK_EQ(nue_reverb_create_q(2, 0, 48000, 9, &low), NUE_ERR_INVALID_ARGUMENT);
}

TEST_CASE(convolver_resampler_limiter_and_spatial_levels) {
    // convolver: BALANCED uses half of the partitions (the tail is shorter), MINIMAL is silent
    std::vector<float> ir(4 * 512, 0.0f);
    ir[10] = 1.0f;                                           // partition 0
    ir[3 * 512 + 20] = 0.5f;                                 // partition 3: only heard with all four
    nue_convolver c = nullptr;
    CHECK_EQ(nue_convolver_create(1, 48000, ir.data(), uint32_t(ir.size()), 1, 48000, 512, &c), NUE_OK);
    auto run = [&](uint32_t q) {
        nue_convolver_reset(c);
        nue_convolver_set_quality(c, q);
        std::vector<float> x(4096, 0.0f);
        x[0] = 1.0f;
        nue_convolver_process(c, x.data(), 4096);
        return x;
    };
    auto full = run(0), half = run(1), off = run(3);
    CHECK_NEAR(full[512 + 10], 1.0, 1e-4);
    CHECK_NEAR(full[512 + 3 * 512 + 20], 0.5, 1e-4);
    CHECK_NEAR(half[512 + 10], 1.0, 1e-4);
    CHECK(std::fabs(half[512 + 3 * 512 + 20]) < 1e-4);       // partition 3 dropped
    for (float v : off) CHECK_EQ(v, 0.0f);
    CHECK(nue_convolver_memory_bytes(48000, 2, 512) > nue_convolver_memory_bytes(24000, 2, 512));
    nue_convolver_destroy(c);

    // resampler: changing the quality of a running stream keeps the signal continuous and the memory estimate grows with the quality
    nue_resampler r = nullptr;
    CHECK_EQ(nue_resampler_create(1, 44100, 48000, NUE_RESAMPLE_HIGH, &r), NUE_OK);
    std::vector<float> tone(44100), out;
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = float(0.5 * std::sin(2.0 * kPi * 500.0 * double(i) / 44100.0));
    size_t pos = 0;
    for (int blk = 0; blk < 60; ++blk) {
        if (blk == 20) nue_resampler_set_quality(r, NUE_RESAMPLE_FAST);
        if (blk == 40) nue_resampler_set_quality(r, NUE_RESAMPLE_BEST);
        float tmp[800];
        uint32_t u = 0, m = 0;
        nue_resampler_process(r, &tone[pos], 600, &u, tmp, 800, &m);
        pos += u;
        out.insert(out.end(), tmp, tmp + m);
    }
    double max_jump = 0;
    for (size_t i = 1; i < out.size(); ++i) max_jump = std::max(max_jump, double(std::fabs(out[i] - out[i - 1])));
    CHECK(max_jump < 0.5 * 2.0 * kPi * 500.0 / 48000.0 * 1.2);         // never more than the tone's own slope
    CHECK(nue_resampler_memory_bytes(2, 44100, 48000, NUE_RESAMPLE_BEST) > nue_resampler_memory_bytes(2, 44100, 48000, NUE_RESAMPLE_FAST));
    nue_resampler_destroy(r);

    // limiter: at LOW the true-peak detector is off (sample peak limiting only), the latency does not change
    nue_limiter_desc ld;
    nue_limiter_desc_default(&ld, 1, 48000);
    ld.ceiling_db = -1.0f; ld.flags = NUE_LIMITER_TRUE_PEAK;
    nue_limiter l = nullptr;
    CHECK_EQ(nue_limiter_create(&ld, &l), NUE_OK);
    const uint32_t lat = nue_limiter_latency_frames(l);
    nue_limiter_set_quality(l, NUE_QUALITY_LOW);
    CHECK_EQ(nue_limiter_latency_frames(l), lat);
    std::vector<float> t(24000);
    for (size_t i = 0; i < t.size(); ++i) t[i] = float(1.2 * std::sin(2.0 * kPi * 12000.0 * double(i) / 48000.0 + kPi / 4.0));     // fs/4: samples sit at 0.85
    nue_limiter_process(l, t.data(), 24000);
    double sp = 0;
    for (float v : t) sp = std::max(sp, double(std::fabs(v)));
    CHECK(sp > 0.8);                                                   // nothing was limited: the sample peaks (0.85) are under the ceiling (0.89) although the true peak (1.2) is not
    nue_limiter_destroy(l);

    // spatial: binaural becomes panning at LOW, the HRTF becomes the head model at BALANCED
    nue_spatial_desc d;
    NUE_STRUCT_INIT(&d);
    d.mode = NUE_SPATIAL_BINAURAL; d.sample_rate = 48000;
    nue_spatial sp3 = nullptr;
    CHECK_EQ(nue_spatial_create(&d, &sp3), NUE_OK);
    float az[1] = {0}, el[1] = {0}, irs[16] = {1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
    CHECK_EQ(nue_spatial_set_hrtf(sp3, az, el, irs, 1, 8, 48000), NUE_OK);
    nue_spatial_source src = nullptr;
    nue_spatial_source_create(sp3, &src);
    nue_spatial_world w;
    nue_spatial_world_default(&w);
    nue_spatial_source_params p;
    nue_spatial_source_params_default(&p);
    p.position = {1, 0, 1};
    std::vector<float> mono(256, 0.2f), mix(512);
    const char* want[4] = {"hrtf", "binaural", "pan", "pan"};
    for (uint32_t q = 0; q < 4; ++q) {
        nue_spatial_set_quality(sp3, q);
        nue_spatial_begin_block(sp3, &w, mix.data(), 256);
        nue_spatial_render_source(src, &p, mono.data());
        nue_spatial_end_block(sp3);
        CHECK_STR(nue_spatial_active_renderer(sp3), want[q]);
    }
    nue_spatial_source_destroy(src);
    nue_spatial_destroy(sp3);
}

// ------------------------------------------------------------------------------------------------------------ choosing a tier

static nue_perf_workload workload() {
    nue_perf_workload w;
    NUE_STRUCT_INIT(&w);
    w.channels = 2; w.sample_rate = 48000; w.voices = 32; w.reverbs = 2; w.convolvers = 1; w.convolver_ir_frames = 96000; w.convolver_ir_channels = 2;
    w.spatial_sources = 24; w.spatial_mode = NUE_SPATIAL_BINAURAL; w.dynamics_chains = 1; w.extra_memory_bytes = 8u << 20;
    return w;
}

TEST_CASE(tier_choice_follows_cpu_and_memory) {
    nue_perf_costs costs;
    nue_perf_costs_default(&costs);
    nue_perf_caps caps;
    NUE_STRUCT_INIT(&caps);
    caps.cpu_logical_cores = 8;
    const nue_perf_workload w = workload();
    // estimates never grow when the tier gets cheaper
    double last_cpu = 1e9;
    uint64_t last_mem = ~0ull;
    for (uint32_t t = 0; t <= 3; ++t) {
        nue_perf_estimate e;
        NUE_STRUCT_INIT(&e);
        CHECK_EQ(nue_perf_estimate_tier(&costs, &caps, &w, t, &e), NUE_OK);
        std::printf("  tier %-8s: %.1f %% of a core, %llu KiB, fits %d\n", nue_perf_tier_name(t), e.cpu_fraction * 100.0, (unsigned long long)(e.memory_bytes / 1024), int(e.fits));
        CHECK(e.cpu_fraction <= last_cpu + 1e-12);
        CHECK(e.memory_bytes <= last_mem);
        last_cpu = e.cpu_fraction; last_mem = e.memory_bytes;
    }
    // a strong machine takes everything
    nue_perf_costs fast = costs;
    for (double& v : fast.resample_voice) v *= 0.1;
    fast.reverb_full *= 0.1; fast.reverb_low *= 0.1; fast.convolver_partition *= 0.1; fast.spatial_pan *= 0.1; fast.spatial_binaural *= 0.1; fast.dynamics *= 0.1;
    nue_perf_estimate e;
    NUE_STRUCT_INIT(&e);
    CHECK_EQ(nue_perf_choose_tier(&fast, &caps, &w, &e), NUE_OK);
    CHECK_EQ(e.tier, uint32_t(NUE_QUALITY_FULL));
    CHECK(e.fits);
    // the default (slow phone) table cannot afford the whole workload: a lower tier is chosen and it fits
    CHECK_EQ(nue_perf_choose_tier(&costs, &caps, &w, &e), NUE_OK);
    CHECK(e.tier > NUE_QUALITY_FULL);
    CHECK(e.fits);
    // little memory: the convolver and reverbs force a cheaper tier even though the CPU is fast
    nue_perf_caps small = caps;
    small.memory_available = 40u << 20;                        // 20 % of it = 8 MiB, the workload's extra memory alone is 8 MiB
    CHECK_EQ(nue_perf_choose_tier(&fast, &small, &w, &e), NUE_OK);
    CHECK(!e.fits || e.tier > NUE_QUALITY_FULL);
    // not even the lowest tier fits: said so (fits = false) instead of pretending
    nue_perf_caps tiny = caps;
    tiny.memory_available = 1u << 20;
    CHECK_EQ(nue_perf_choose_tier(&fast, &tiny, &w, &e), NUE_OK);
    CHECK_EQ(e.tier, uint32_t(NUE_QUALITY_MINIMAL));
    CHECK(!e.fits);
    nue_perf_costs hopeless = costs;
    for (double& v : hopeless.resample_voice) v *= 1000.0;
    CHECK_EQ(nue_perf_choose_tier(&hopeless, &caps, &w, &e), NUE_OK);
    CHECK(!e.fits);
    // a single-core machine gets half the CPU budget
    nue_perf_caps one = caps;
    one.cpu_logical_cores = 1;
    nue_perf_estimate e8, e1;
    NUE_STRUCT_INIT(&e8); NUE_STRUCT_INIT(&e1);
    nue_perf_choose_tier(&costs, &caps, &w, &e8);
    nue_perf_choose_tier(&costs, &one, &w, &e1);
    CHECK(e1.tier >= e8.tier);

    // plans
    nue_perf_plan pl;
    CHECK_EQ(nue_perf_get_plan(NUE_QUALITY_FULL, &pl), NUE_OK);
    CHECK_EQ(pl.resample_quality, NUE_RESAMPLE_HIGH);
    CHECK(pl.hrtf_on && pl.true_peak_on && pl.reverb_on);
    CHECK_EQ(nue_perf_get_plan(NUE_QUALITY_LOW, &pl), NUE_OK);
    CHECK(!pl.hrtf_on && !pl.true_peak_on && pl.reverb_on);
    CHECK_EQ(pl.max_spatial_mode, NUE_SPATIAL_PAN);
    CHECK_EQ(nue_perf_get_plan(NUE_QUALITY_MINIMAL, &pl), NUE_OK);
    CHECK(!pl.reverb_on && !pl.convolver_on);
    CHECK_NEAR(pl.voice_scale, 0.35, 1e-6);
    CHECK_EQ(nue_perf_get_plan(7, &pl), NUE_ERR_INVALID_ARGUMENT);
}

TEST_CASE(calibration_measures_this_machine) {
    nue_perf_costs c;
    NUE_STRUCT_INIT(&c);
    CHECK_EQ(nue_perf_calibrate(&c), NUE_OK);
    std::printf("  calibration took %.1f ms: voice %.4f / %.4f / %.4f / %.4f, reverb %.4f / %.4f, partition %.5f, pan %.4f, binaural %.4f, dynamics %.4f (cores of one)\n",
                c.measured_ms, c.resample_voice[0], c.resample_voice[1], c.resample_voice[2], c.resample_voice[3], c.reverb_full, c.reverb_low, c.convolver_partition,
                c.spatial_pan, c.spatial_binaural, c.dynamics);
    for (double v : c.resample_voice) CHECK(v > 0 && std::isfinite(v));
    CHECK(c.reverb_full > 0 && c.reverb_low > 0 && c.convolver_partition > 0 && c.spatial_pan > 0 && c.spatial_binaural > 0 && c.dynamics > 0);
    CHECK(c.measured_ms < 1500.0);
    nue_perf_costs again;
    NUE_STRUCT_INIT(&again);
    CHECK_EQ(nue_perf_calibrate(&again), NUE_OK);
    CHECK_EQ(again.reverb_full, c.reverb_full);                          // cached
    // the tier this machine would pick for the example workload
    nue_perf_caps caps;
    NUE_STRUCT_INIT(&caps);
    caps.cpu_logical_cores = 4;
    nue_perf_estimate e;
    NUE_STRUCT_INIT(&e);
    const nue_perf_workload w = workload();
    CHECK_EQ(nue_perf_choose_tier(&c, &caps, &w, &e), NUE_OK);
    std::printf("  this machine: tier %s (%.1f %% of a core, %llu KiB)\n", nue_perf_tier_name(e.tier), e.cpu_fraction * 100.0, (unsigned long long)(e.memory_bytes / 1024));
}

// ------------------------------------------------------------------------------------------------------------ the governor

struct Log { std::vector<uint32_t> tiers; std::vector<int> reasons; };
static void NUE_CALL on_change(void* ud, nue_perf_tier, nue_perf_tier to, nue_perf_reason why) {
    Log* l = static_cast<Log*>(ud);
    l->tiers.push_back(to);
    l->reasons.push_back(int(why));
}

static nue_perf_tier rep(nue_perf g, nue_perf_sample s) { return nue_perf_report(g, &s); }

static nue_perf_sample sample(uint32_t dt, float load, uint32_t underruns = 0, uint32_t pressure = 0) {
    nue_perf_sample s;
    NUE_STRUCT_INIT(&s);
    s.dt_ms = dt; s.cpu_load = load; s.underruns = underruns; s.memory_pressure = pressure;
    return s;
}

TEST_CASE(governor_steps_down_fast_and_up_slowly_with_back_off) {
    Log log;
    nue_perf_desc d;
    nue_perf_desc_default(&d);
    d.on_change = on_change; d.userdata = &log;
    nue_perf g = nullptr;
    CHECK_EQ(nue_perf_create(&d, &g), NUE_OK);
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_FULL));
    CHECK(nue_perf_is_automatic(g));
    // a normal load changes nothing, even for a long time
    for (int i = 0; i < 1000; ++i) rep(g, sample(10, 0.6f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_FULL));
    CHECK_EQ(nue_perf_change_count(g), 0u);
    // a short spike is ignored (50 ms of saturation, the threshold is 120)
    for (int i = 0; i < 5; ++i) rep(g, sample(10, 0.95f));
    for (int i = 0; i < 100; ++i) rep(g, sample(10, 0.5f));
    CHECK_EQ(nue_perf_change_count(g), 0u);
    // sustained saturation: one step down once 120 ms have passed, then one more every 250 ms while it lasts, down to MINIMAL and no further
    uint32_t t = 0;
    uint32_t after_first = 0;
    for (int i = 0; i < 12; ++i) { rep(g, sample(10, 0.95f)); t += 10; if (!after_first && nue_perf_get_tier(g) == NUE_QUALITY_BALANCED) after_first = t; }
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_BALANCED));
    CHECK(after_first >= 120 && after_first <= 130);
    for (int i = 0; i < 200; ++i) rep(g, sample(10, 0.97f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_MINIMAL));
    for (int i = 0; i < 100; ++i) rep(g, sample(10, 1.5f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_MINIMAL));
    CHECK_EQ(log.tiers.size(), size_t(3));
    CHECK_EQ(log.reasons[0], int(NUE_PERF_REASON_LOAD));
    // calm: back up one tier per 5 s of low load, not before
    for (int i = 0; i < 480; ++i) rep(g, sample(10, 0.2f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_MINIMAL));
    for (int i = 0; i < 30; ++i) rep(g, sample(10, 0.2f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_LOW));
    CHECK_EQ(log.reasons.back(), int(NUE_PERF_REASON_RECOVERED));
    // that step did not hold: an underrun right away drops it again (by an underrun) and the next recovery needs twice as long
    for (int i = 0; i < 30; ++i) rep(g, sample(10, 0.3f));
    rep(g, sample(10, 0.9f, 3));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_MINIMAL));
    CHECK_EQ(log.reasons.back(), int(NUE_PERF_REASON_UNDERRUN));
    for (int i = 0; i < 700; ++i) rep(g, sample(10, 0.2f));      // 7 s: enough for the first time, not for the backed-off one
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_MINIMAL));
    for (int i = 0; i < 400; ++i) rep(g, sample(10, 0.2f));      // 11 s in all: the doubled 10 s have passed
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_LOW));
    // the user's performance switch: a fixed tier wins over the automatic logic, and automatic mode takes over again
    CHECK_EQ(nue_perf_force_tier(g, NUE_QUALITY_FULL), NUE_OK);
    CHECK(!nue_perf_is_automatic(g));
    for (int i = 0; i < 100; ++i) rep(g, sample(10, 1.5f, 5));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_FULL));
    CHECK_EQ(log.reasons.back(), int(NUE_PERF_REASON_MANUAL));
    CHECK_EQ(nue_perf_set_automatic(g), NUE_OK);
    for (int i = 0; i < 40; ++i) rep(g, sample(10, 1.2f));
    CHECK(nue_perf_get_tier(g) > NUE_QUALITY_FULL);
    nue_perf_destroy(g);
}

TEST_CASE(governor_follows_memory_pressure_and_the_limits_of_the_range) {
    nue_perf_desc d;
    nue_perf_desc_default(&d);
    d.best_tier = NUE_QUALITY_BALANCED; d.worst_tier = NUE_QUALITY_LOW; d.start_tier = NUE_QUALITY_BALANCED;
    nue_perf g = nullptr;
    CHECK_EQ(nue_perf_create(&d, &g), NUE_OK);
    for (int i = 0; i < 1000; ++i) rep(g, sample(10, 0.95f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_LOW));                 // never below the allowed worst
    for (int i = 0; i < 700; ++i) rep(g, sample(10, 0.1f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_BALANCED));            // never above the allowed best
    for (int i = 0; i < 3000; ++i) rep(g, sample(10, 0.1f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_BALANCED));
    nue_perf_destroy(g);

    Log log;
    nue_perf_desc_default(&d);
    d.on_change = on_change; d.userdata = &log;
    CHECK_EQ(nue_perf_create(&d, &g), NUE_OK);
    rep(g, sample(10, 0.1f, 0, 3));          // the OS reports critical memory pressure
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_LOW));
    CHECK_EQ(log.reasons.back(), int(NUE_PERF_REASON_MEMORY));
    for (int i = 0; i < 2000; ++i) rep(g, sample(10, 0.1f, 0, 3));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_LOW));                 // calm CPU does not undo what the memory needs
    for (int i = 0; i < 600; ++i) rep(g, sample(10, 0.1f, 0, 0));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_BALANCED));            // pressure gone: it climbs back, a step at a time
    nue_perf_destroy(g);
}

TEST_CASE(governor_switches_the_registered_processors_by_itself) {
    nue_perf_desc d;
    nue_perf_desc_default(&d);
    nue_perf g = nullptr;
    CHECK_EQ(nue_perf_create(&d, &g), NUE_OK);
    nue_reverb rv = nullptr;
    CHECK_EQ(nue_reverb_create(2, 0, 48000, &rv), NUE_OK);
    nue_limiter_desc ld;
    nue_limiter_desc_default(&ld, 2, 48000);
    nue_limiter lim = nullptr;
    CHECK_EQ(nue_limiter_create(&ld, &lim), NUE_OK);
    nue_resampler rs = nullptr;
    CHECK_EQ(nue_resampler_create(2, 44100, 48000, NUE_RESAMPLE_HIGH, &rs), NUE_OK);
    CHECK_EQ(nue_perf_register(g, NUE_PERF_REVERB, rv), NUE_OK);
    CHECK_EQ(nue_perf_register(g, NUE_PERF_LIMITER, lim), NUE_OK);
    CHECK_EQ(nue_perf_register(g, NUE_PERF_RESAMPLER, rs), NUE_OK);
    CHECK_EQ(nue_perf_register(g, NUE_PERF_REVERB, rv), NUE_ERR_ALREADY_EXISTS);
    CHECK_EQ(nue_reverb_get_quality(rv), uint32_t(NUE_QUALITY_FULL));
    // saturate until MINIMAL: the reverb is off and the resampler runs the FAST filter (its latency is the shortest)
    const uint32_t full_latency = nue_resampler_latency_frames(rs);
    for (int i = 0; i < 600; ++i) rep(g, sample(10, 0.99f));
    CHECK_EQ(nue_perf_get_tier(g), uint32_t(NUE_QUALITY_MINIMAL));
    CHECK_EQ(nue_reverb_get_quality(rv), uint32_t(NUE_QUALITY_MINIMAL));
    CHECK(nue_resampler_latency_frames(rs) < full_latency);
    std::vector<float> x(256 * 2, 0.5f);
    nue_reverb_process(rv, x.data(), 256);
    for (float v : x) CHECK_EQ(v, 0.0f);
    // a processor registered later gets the current tier at once; unregistered ones are left alone
    nue_reverb rv2 = nullptr;
    CHECK_EQ(nue_reverb_create(2, 0, 48000, &rv2), NUE_OK);
    CHECK_EQ(nue_perf_register(g, NUE_PERF_REVERB, rv2), NUE_OK);
    CHECK_EQ(nue_reverb_get_quality(rv2), uint32_t(NUE_QUALITY_MINIMAL));
    CHECK_EQ(nue_perf_unregister(g, rv2), NUE_OK);
    CHECK_EQ(nue_perf_unregister(g, rv2), NUE_ERR_NOT_FOUND);
    nue_perf_force_tier(g, NUE_QUALITY_FULL);
    CHECK_EQ(nue_reverb_get_quality(rv2), uint32_t(NUE_QUALITY_MINIMAL));
    CHECK_EQ(nue_reverb_get_quality(rv), uint32_t(NUE_QUALITY_FULL));
    nue_reverb_destroy(rv2); nue_reverb_destroy(rv); nue_limiter_destroy(lim); nue_resampler_destroy(rs);
    nue_perf_destroy(g);
}

TEST_CASE(sample_from_the_engine_reads_the_mixer) {
    nue_test::Engine engine;
    nue_mixer_desc md;
    NUE_STRUCT_INIT(&md);
    md.flags = NUE_MIXER_MANUAL; md.sample_rate = 48000; md.channels = 2; md.block_frames = 256;
    nue_mixer mx = nullptr;
    CHECK_EQ(nue_mixer_create(&md, &mx), NUE_OK);
    std::vector<float> out(256 * 2);
    for (int i = 0; i < 8; ++i) nue_mixer_render(mx, out.data(), 256);
    nue_perf_desc d;
    nue_perf_desc_default(&d);
    nue_perf g = nullptr;
    CHECK_EQ(nue_perf_create(&d, &g), NUE_OK);
    nue_perf_sample s;
    NUE_STRUCT_INIT(&s);
    CHECK_EQ(nue_perf_sample_from_engine(g, mx, nullptr, 20, &s), NUE_OK);
    CHECK_EQ(s.dt_ms, 20u);
    CHECK(s.cpu_load >= 0.0f && s.cpu_load < 1.0f);
    CHECK_EQ(s.underruns, 0u);
    CHECK(s.memory_pressure <= 3u);
    nue_perf_caps caps;
    CHECK_EQ(nue_perf_detect(&caps), NUE_OK);
    CHECK(caps.cpu_logical_cores >= 1);
    nue_perf_destroy(g);
    nue_mixer_destroy(mx);
}

TEST_MAIN_BEGIN
    RUN(reverb_levels_keep_the_decay_and_shrink_the_memory);
    RUN(convolver_resampler_limiter_and_spatial_levels);
    RUN(tier_choice_follows_cpu_and_memory);
    RUN(calibration_measures_this_machine);
    RUN(governor_steps_down_fast_and_up_slowly_with_back_off);
    RUN(governor_follows_memory_pressure_and_the_limits_of_the_range);
    RUN(governor_switches_the_registered_processors_by_itself);
    RUN(sample_from_the_engine_reads_the_mixer);
TEST_MAIN_END
