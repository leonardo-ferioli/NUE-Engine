// Audio performance mode: calibration of the processors on this machine, tier choice for a workload (CPU and memory), and the run-time governor that
// steps the quality down when the audio saturates and back up when there is room again. See include/nue/audio_perf.h.
#include "nue/audio_perf.h"
#include "nue/memory.h"
#include "nue/system.h"
#include "dsp/common.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <new>
#include <vector>

namespace {

const char* const kTierNames[4] = {"full", "balanced", "low", "minimal"};

nue_perf_plan make_plan(nue_perf_tier tier) {
    static const nue_resample_quality rq[4] = {NUE_RESAMPLE_HIGH, NUE_RESAMPLE_MEDIUM, NUE_RESAMPLE_FAST, NUE_RESAMPLE_FAST};
    static const float vs[4] = {1.0f, 0.75f, 0.5f, 0.35f};
    static const uint32_t blk[4] = {256, 256, 512, 1024};
    static const float irf[4] = {1.0f, 0.5f, 0.25f, 0.0f};
    nue_perf_plan p;
    std::memset(&p, 0, sizeof(p));
    p.struct_size = sizeof(p);
    p.tier = tier;
    p.resample_quality = rq[tier]; p.voice_scale = vs[tier]; p.block_frames_hint = blk[tier]; p.ir_fraction = irf[tier];
    p.reverb_on = tier < NUE_QUALITY_MINIMAL; p.convolver_on = tier < NUE_QUALITY_MINIMAL;
    p.true_peak_on = tier < NUE_QUALITY_LOW; p.hrtf_on = tier == NUE_QUALITY_FULL;
    p.max_spatial_mode = tier >= NUE_QUALITY_LOW ? NUE_SPATIAL_PAN : (tier == NUE_QUALITY_BALANCED ? NUE_SPATIAL_BINAURAL : NUE_SPATIAL_AMBISONIC);
    return p;
}

// ---------------------------------------------------------------------------------------------------------------- calibration

template <class F>
double seconds_per_call(F&& fn) {
    using clock = std::chrono::steady_clock;
    fn();                                                                   // warm up (page in tables, first allocation)
    int runs = 0;
    const auto t0 = clock::now();
    auto now = t0;
    do { fn(); ++runs; now = clock::now(); } while (runs < 4 || std::chrono::duration<double>(now - t0).count() < 0.0015);
    return std::chrono::duration<double>(now - t0).count() / double(runs);
}

constexpr uint32_t kBlock = 512;
constexpr double kBlockSeconds = double(kBlock) / 48000.0;

std::mutex g_cal_mutex;
bool g_cal_done = false;
nue_perf_costs g_cal;

void run_calibration(nue_perf_costs& c) {
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    std::memset(&c, 0, sizeof(c));
    c.struct_size = sizeof(c);
    std::vector<float> in(size_t(kBlock) * 2), out(size_t(kBlock) * 4);
    uint32_t seed = 1;
    for (float& v : in) { seed = seed * 1664525u + 1013904223u; v = float(int32_t(seed)) * (0.25f / 2147483648.0f); }
    for (int q = 0; q < 4; ++q) {
        nue_resampler r = nullptr;
        if (NUE_FAILED(nue_resampler_create(2, 44100, 48000, nue_resample_quality(q), &r))) continue;
        c.resample_voice[q] = seconds_per_call([&] { uint32_t u = 0, m = 0; nue_resampler_process(r, in.data(), kBlock, &u, out.data(), kBlock * 2, &m); }) / kBlockSeconds;
        nue_resampler_destroy(r);
    }
    for (int k = 0; k < 2; ++k) {
        nue_reverb rv = nullptr;
        if (NUE_FAILED(nue_reverb_create_q(2, 0, 48000, k == 0 ? NUE_QUALITY_FULL : NUE_QUALITY_LOW, &rv))) continue;
        nue_reverb_set_quality(rv, k == 0 ? NUE_QUALITY_FULL : NUE_QUALITY_LOW);
        std::vector<float> buf = in;
        const double t = seconds_per_call([&] { std::copy(in.begin(), in.end(), buf.begin()); nue_reverb_process(rv, buf.data(), kBlock); }) / kBlockSeconds;
        (k == 0 ? c.reverb_full : c.reverb_low) = t;
        nue_reverb_destroy(rv);
    }
    {
        std::vector<float> ir(size_t(4096) * 2, 0.0f);
        for (size_t i = 0; i < ir.size(); ++i) ir[i] = float(std::sin(double(i) * 0.37)) * 0.01f;
        nue_convolver cv = nullptr;
        if (!NUE_FAILED(nue_convolver_create(2, 48000, ir.data(), 4096, 2, 48000, kBlock, &cv))) {
            std::vector<float> buf = in;
            const double t = seconds_per_call([&] { std::copy(in.begin(), in.end(), buf.begin()); nue_convolver_process(cv, buf.data(), kBlock); }) / kBlockSeconds;
            c.convolver_partition = t / 8.0;
            nue_convolver_destroy(cv);
        }
    }
    for (int m = 0; m < 2; ++m) {
        nue_spatial_desc d;
        NUE_STRUCT_INIT(&d);
        d.mode = m == 0 ? NUE_SPATIAL_PAN : NUE_SPATIAL_BINAURAL; d.sample_rate = 48000; d.max_block_frames = kBlock;
        nue_spatial sp = nullptr;
        if (NUE_FAILED(nue_spatial_create(&d, &sp))) continue;
        nue_spatial_source src = nullptr;
        nue_spatial_source_create(sp, &src);
        nue_spatial_world w;
        nue_spatial_world_default(&w);
        nue_spatial_source_params p;
        nue_spatial_source_params_default(&p);
        p.position = {2.0f, 0.0f, 3.0f};
        std::vector<float> mono(kBlock, 0.1f), mix(size_t(kBlock) * 2);
        const double t = seconds_per_call([&] {
            nue_spatial_begin_block(sp, &w, mix.data(), kBlock);
            nue_spatial_render_source(src, &p, mono.data());
            nue_spatial_end_block(sp);
        }) / kBlockSeconds;
        (m == 0 ? c.spatial_pan : c.spatial_binaural) = t;
        nue_spatial_source_destroy(src);
        nue_spatial_destroy(sp);
    }
    {
        nue_compressor_desc cd;
        nue_compressor_desc_default(&cd, 2, 48000);
        nue_limiter_desc ld;
        nue_limiter_desc_default(&ld, 2, 48000);
        nue_compressor comp = nullptr;
        nue_limiter lim = nullptr;
        if (!NUE_FAILED(nue_compressor_create(&cd, &comp)) && !NUE_FAILED(nue_limiter_create(&ld, &lim))) {
            std::vector<float> buf = in;
            c.dynamics = seconds_per_call([&] { std::copy(in.begin(), in.end(), buf.begin()); nue_compressor_process(comp, buf.data(), kBlock); nue_limiter_process(lim, buf.data(), kBlock); }) / kBlockSeconds;
        }
        nue_compressor_destroy(comp);
        nue_limiter_destroy(lim);
    }
    c.measured_ms = std::chrono::duration<double, std::milli>(clock::now() - start).count();
}

double scale_for(uint32_t channels, uint32_t rate) { return (rate ? double(rate) / 48000.0 : 1.0) * (channels > 2 ? double(channels) / 2.0 : 1.0); }

}  // namespace

// ---------------------------------------------------------------------------------------------------------------- governor

struct nue_perf_s {
    nue_perf_desc d;
    std::mutex mu;
    std::atomic<uint32_t> tier{0};
    std::atomic<uint32_t> forced{0};                 // 0 automatic, 1 forced
    std::atomic<uint32_t> changes{0};
    struct Target { nue_perf_target_kind kind; void* handle; };
    std::vector<Target> targets;
    // automatic logic
    uint64_t clock_ms = 0, last_change_ms = 0, last_upgrade_ms = 0, last_degrade_ms = 0;
    uint32_t over_ms = 0, calm_ms = 0, recover_need_ms = 5000;
    uint64_t last_underruns = 0;                     // for nue_perf_sample_from_engine

    static void apply_one(const Target& g, uint32_t t) {
        const nue_perf_plan plan = make_plan(t);
        switch (g.kind) {
        case NUE_PERF_RESAMPLER: nue_resampler_set_quality(static_cast<nue_resampler>(g.handle), plan.resample_quality); break;
        case NUE_PERF_REVERB: nue_reverb_set_quality(static_cast<nue_reverb>(g.handle), t); break;
        case NUE_PERF_CONVOLVER: nue_convolver_set_quality(static_cast<nue_convolver>(g.handle), t); break;
        case NUE_PERF_COMPRESSOR: nue_compressor_set_quality(static_cast<nue_compressor>(g.handle), t); break;
        case NUE_PERF_LIMITER: nue_limiter_set_quality(static_cast<nue_limiter>(g.handle), t); break;
        case NUE_PERF_DRC: nue_drc_set_quality(static_cast<nue_drc>(g.handle), t); break;
        case NUE_PERF_SPATIAL: nue_spatial_set_quality(static_cast<nue_spatial>(g.handle), t); break;
        }
    }
    void apply(uint32_t t) { for (const Target& g : targets) apply_one(g, t); }
};

extern "C" {

NUE_API const char* NUE_CALL nue_perf_tier_name(nue_perf_tier t) { return t < 4 ? kTierNames[t] : "unknown"; }

NUE_API nue_result NUE_CALL nue_perf_get_plan(nue_perf_tier tier, nue_perf_plan* out) {
    if (!out || tier > NUE_QUALITY_MINIMAL) return NUE_ERR_INVALID_ARGUMENT;
    *out = make_plan(tier);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_perf_calibrate(nue_perf_costs* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    std::lock_guard<std::mutex> lk(g_cal_mutex);
    if (!g_cal_done) { run_calibration(g_cal); g_cal_done = true; }
    *out = g_cal;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_perf_costs_default(nue_perf_costs* c) {
    std::memset(c, 0, sizeof(*c));
    c->struct_size = sizeof(*c);
    // a mid-range phone core, with some margin (measured values on a desktop are 3-10 times lower)
    c->resample_voice[0] = 0.0040; c->resample_voice[1] = 0.0075; c->resample_voice[2] = 0.014; c->resample_voice[3] = 0.028;
    c->reverb_full = 0.030; c->reverb_low = 0.014;
    c->convolver_partition = 0.0025;
    c->spatial_pan = 0.0010; c->spatial_binaural = 0.0035;
    c->dynamics = 0.0035;
}

NUE_API nue_result NUE_CALL nue_perf_detect(nue_perf_caps* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    std::memset(out, 0, sizeof(*out));
    out->struct_size = sizeof(*out);
    nue_memory_info mi;
    NUE_STRUCT_INIT(&mi);
    if (!NUE_FAILED(nue_memory_get_info(&mi))) out->memory_available = mi.process_available ? mi.process_available : mi.physical_available;
    nue_system_info si;
    NUE_STRUCT_INIT(&si);
    if (!NUE_FAILED(nue_system_get_info(&si))) out->cpu_logical_cores = si.cpu_logical_cores;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_perf_estimate_tier(const nue_perf_costs* costs, const nue_perf_caps* caps, const nue_perf_workload* w, nue_perf_tier tier, nue_perf_estimate* out) {
    if (!costs || !caps || !w || !out || tier > NUE_QUALITY_MINIMAL) return NUE_ERR_INVALID_ARGUMENT;
    const nue_perf_plan plan = make_plan(tier);
    const uint32_t ch = w->channels ? w->channels : 2;
    const uint32_t rate = w->sample_rate ? w->sample_rate : 48000;
    const double sc = scale_for(ch, rate);
    double cpu = 0;
    uint64_t mem = w->extra_memory_bytes;
    const uint32_t voices = uint32_t(std::ceil(double(w->voices) * plan.voice_scale));
    cpu += double(voices) * costs->resample_voice[plan.resample_quality] * sc;
    mem += uint64_t(voices) * nue_resampler_memory_bytes(2, 44100, double(rate), plan.resample_quality);
    if (plan.reverb_on) {
        cpu += double(w->reverbs) * (tier >= NUE_QUALITY_LOW ? costs->reverb_low : costs->reverb_full) * sc;
        mem += uint64_t(w->reverbs) * nue_reverb_memory_bytes(ch, rate, tier);
    }
    if (plan.convolver_on && w->convolvers) {
        const uint32_t ir = uint32_t(double(w->convolver_ir_frames) * plan.ir_fraction);
        const double parts = std::ceil(double(ir) / 512.0);
        cpu += double(w->convolvers) * parts * costs->convolver_partition * (w->convolver_ir_channels > 1 ? 1.0 : 0.55) * sc;
        mem += uint64_t(w->convolvers) * nue_convolver_memory_bytes(ir, w->convolver_ir_channels ? w->convolver_ir_channels : 1, 512);
    }
    if (w->spatial_sources) {
        double per = costs->spatial_pan;
        if (w->spatial_mode == NUE_SPATIAL_BINAURAL && tier < NUE_QUALITY_LOW) per = costs->spatial_binaural;
        else if (w->spatial_mode == NUE_SPATIAL_AMBISONIC) per = costs->spatial_pan * (tier == NUE_QUALITY_FULL ? 2.5 : 1.8);
        cpu += double(w->spatial_sources) * per * sc;
        mem += uint64_t(w->spatial_sources) * 4096;
    }
    cpu += double(w->dynamics_chains) * costs->dynamics * sc;
    mem += uint64_t(w->dynamics_chains) * 64 * 1024;
    float headroom = caps->cpu_headroom > 0 ? caps->cpu_headroom : 0.6f;
    if (caps->cpu_logical_cores == 1) headroom *= 0.5f;                       // the game shares the only core
    const float mf = caps->memory_fraction > 0 ? caps->memory_fraction : 0.2f;
    const bool mem_ok = caps->memory_available == 0 || double(mem) <= double(caps->memory_available) * double(mf);
    out->struct_size = sizeof(*out);
    out->tier = tier; out->cpu_fraction = cpu; out->memory_bytes = mem;
    out->fits = (cpu <= double(headroom) && mem_ok) ? NUE_TRUE : NUE_FALSE;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_perf_choose_tier(const nue_perf_costs* costs, const nue_perf_caps* caps, const nue_perf_workload* w, nue_perf_estimate* out) {
    if (!costs || !caps || !w || !out) return NUE_ERR_INVALID_ARGUMENT;
    for (uint32_t t = 0; t <= NUE_QUALITY_MINIMAL; ++t) {
        nue_perf_estimate e;
        NUE_STRUCT_INIT(&e);
        nue_result r = nue_perf_estimate_tier(costs, caps, w, t, &e);
        if (NUE_FAILED(r)) return r;
        if (e.fits || t == NUE_QUALITY_MINIMAL) { *out = e; return NUE_OK; }
    }
    return NUE_ERR_FAILED;
}

NUE_API void NUE_CALL nue_perf_desc_default(nue_perf_desc* d) {
    std::memset(d, 0, sizeof(*d));
    d->struct_size = sizeof(*d);
    d->start_tier = NUE_QUALITY_FULL; d->best_tier = NUE_QUALITY_FULL; d->worst_tier = NUE_QUALITY_MINIMAL;
    d->degrade_load = 0.80f; d->recover_load = 0.45f; d->degrade_after_ms = 120; d->recover_after_ms = 5000;
}

NUE_API nue_result NUE_CALL nue_perf_create(const nue_perf_desc* d, nue_perf* out) {
    if (!d || !out || d->start_tier > NUE_QUALITY_MINIMAL || d->best_tier > d->worst_tier || d->worst_tier > NUE_QUALITY_MINIMAL) return NUE_ERR_INVALID_ARGUMENT;
    auto* g = new (std::nothrow) nue_perf_s();
    if (!g) return NUE_ERR_OUT_OF_MEMORY;
    g->d = *d;
    if (g->d.degrade_load <= 0) g->d.degrade_load = 0.80f;
    if (g->d.recover_load <= 0) g->d.recover_load = 0.45f;
    if (!g->d.degrade_after_ms) g->d.degrade_after_ms = 120;
    if (!g->d.recover_after_ms) g->d.recover_after_ms = 5000;
    g->recover_need_ms = g->d.recover_after_ms;
    g->targets.reserve(64);
    g->tier.store(std::min(std::max(d->start_tier, d->best_tier), d->worst_tier));
    *out = g;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_perf_destroy(nue_perf g) { delete g; }

NUE_API nue_result NUE_CALL nue_perf_register(nue_perf g, nue_perf_target_kind kind, void* handle) {
    if (!g || !handle || kind < NUE_PERF_RESAMPLER || kind > NUE_PERF_SPATIAL) return NUE_ERR_INVALID_ARGUMENT;
    std::lock_guard<std::mutex> lk(g->mu);
    if (g->targets.size() >= 64) return NUE_ERR_OVERFLOW;
    for (const auto& t : g->targets) if (t.handle == handle) return NUE_ERR_ALREADY_EXISTS;
    g->targets.push_back({kind, handle});
    nue_perf_s::apply_one(g->targets.back(), g->tier.load());
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_perf_unregister(nue_perf g, void* handle) {
    if (!g || !handle) return NUE_ERR_INVALID_ARGUMENT;
    std::lock_guard<std::mutex> lk(g->mu);
    for (size_t i = 0; i < g->targets.size(); ++i) if (g->targets[i].handle == handle) { g->targets.erase(g->targets.begin() + long(i)); return NUE_OK; }
    return NUE_ERR_NOT_FOUND;
}

static void change_tier(nue_perf_s* g, uint32_t to, nue_perf_reason why, nue_perf_change_fn* cb, void** ud, uint32_t* old_out) {
    const uint32_t old = g->tier.load();
    if (old == to) { *cb = nullptr; return; }
    g->tier.store(to);
    g->apply(to);
    g->changes.fetch_add(1);
    g->last_change_ms = g->clock_ms;
    g->over_ms = g->calm_ms = 0;
    *old_out = old; *cb = g->d.on_change; *ud = g->d.userdata;
    (void)why;
}

NUE_API nue_perf_tier NUE_CALL nue_perf_report(nue_perf g, const nue_perf_sample* s) {
    if (!g || !s) return 0;
    std::unique_lock<std::mutex> lk(g->mu, std::try_to_lock);
    if (!lk.owns_lock()) return g->tier.load();
    g->clock_ms += s->dt_ms;
    if (g->forced.load()) return g->tier.load();
    const uint32_t tier = g->tier.load();
    nue_perf_change_fn cb = nullptr;
    void* ud = nullptr;
    uint32_t old = tier, to = tier;
    nue_perf_reason why = NUE_PERF_REASON_LOAD;
    const uint32_t floor_mem = s->memory_pressure >= 3 ? NUE_QUALITY_LOW : (s->memory_pressure >= 2 ? NUE_QUALITY_BALANCED : NUE_QUALITY_FULL);
    const uint32_t worst = g->d.worst_tier, best = g->d.best_tier;
    const uint64_t since = g->clock_ms - g->last_change_ms;
    auto degrade = [&](nue_perf_reason r) {
        if (to < worst) {
            to = to + 1; why = r;
            if (g->last_upgrade_ms && g->clock_ms - g->last_upgrade_ms < 30000) g->recover_need_ms = std::min<uint32_t>(60000, g->recover_need_ms * 2);   // the last step up did not hold: wait longer next time
            g->last_degrade_ms = g->clock_ms;
        }
    };
    if (tier < floor_mem && floor_mem <= worst) {                         // the OS is short of memory: go to the tier that leaves it alone at once
        to = floor_mem; why = NUE_PERF_REASON_MEMORY;
    } else if (s->underruns > 0 && since >= 250) {
        degrade(NUE_PERF_REASON_UNDERRUN);
    } else if (s->cpu_load >= g->d.degrade_load) {
        g->over_ms += s->dt_ms;
        g->calm_ms = 0;
        const uint32_t need = s->cpu_load >= 1.0f ? g->d.degrade_after_ms / 2 : g->d.degrade_after_ms;
        if (g->over_ms >= need && since >= 250) degrade(NUE_PERF_REASON_LOAD);
    } else {
        g->over_ms = g->over_ms > s->dt_ms ? g->over_ms - s->dt_ms : 0;
        if (s->cpu_load <= g->d.recover_load && s->underruns == 0 && tier > best && tier - 1 >= floor_mem) {
            g->calm_ms += s->dt_ms;
            if (g->calm_ms >= g->recover_need_ms) { to = tier - 1; why = NUE_PERF_REASON_RECOVERED; g->last_upgrade_ms = g->clock_ms; }
        } else {
            g->calm_ms = 0;
        }
        if (g->last_degrade_ms && g->clock_ms - g->last_degrade_ms > 120000) g->recover_need_ms = g->d.recover_after_ms;     // two quiet minutes: forget the back-off
    }
    if (to != tier) change_tier(g, to, why, &cb, &ud, &old);
    const uint32_t now = g->tier.load();
    lk.unlock();
    if (cb) cb(ud, old, to, why);
    return now;
}

NUE_API nue_result NUE_CALL nue_perf_sample_from_engine(nue_perf g, nue_mixer mixer, nue_audio_stream stream, uint32_t dt_ms, nue_perf_sample* out) {
    if (!g || !out) return NUE_ERR_INVALID_ARGUMENT;
    std::memset(out, 0, sizeof(*out));
    out->struct_size = sizeof(*out);
    out->dt_ms = dt_ms;
    if (mixer) { nue_mixer_stats ms; NUE_STRUCT_INIT(&ms); if (!NUE_FAILED(nue_mixer_get_stats(mixer, &ms))) out->cpu_load = ms.cpu_load; }
    if (stream) {
        nue_audio_stream_stats ss;
        NUE_STRUCT_INIT(&ss);
        if (!NUE_FAILED(nue_audio_stream_get_stats(stream, &ss))) {
            out->cpu_load = std::max(out->cpu_load, ss.cpu_load);
            std::lock_guard<std::mutex> lk(g->mu);
            const uint64_t d = ss.underruns >= g->last_underruns ? ss.underruns - g->last_underruns : 0;
            g->last_underruns = ss.underruns;
            out->underruns = uint32_t(std::min<uint64_t>(d, 1000));
        }
    }
    nue_memory_info mi;
    NUE_STRUCT_INIT(&mi);
    if (!NUE_FAILED(nue_memory_get_info(&mi))) out->memory_pressure = uint32_t(mi.pressure);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_perf_force_tier(nue_perf g, nue_perf_tier tier) {
    if (!g || tier > NUE_QUALITY_MINIMAL) return NUE_ERR_INVALID_ARGUMENT;
    nue_perf_change_fn cb = nullptr;
    void* ud = nullptr;
    uint32_t old = 0;
    {
        std::lock_guard<std::mutex> lk(g->mu);
        g->forced.store(1);
        change_tier(g, tier, NUE_PERF_REASON_MANUAL, &cb, &ud, &old);
    }
    if (cb) cb(ud, old, tier, NUE_PERF_REASON_MANUAL);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_perf_set_automatic(nue_perf g) {
    if (!g) return NUE_ERR_INVALID_ARGUMENT;
    std::lock_guard<std::mutex> lk(g->mu);
    g->forced.store(0);
    g->over_ms = g->calm_ms = 0;
    return NUE_OK;
}

NUE_API nue_perf_tier NUE_CALL nue_perf_get_tier(nue_perf g) { return g ? g->tier.load() : 0; }
NUE_API nue_bool NUE_CALL nue_perf_is_automatic(nue_perf g) { return g && !g->forced.load() ? NUE_TRUE : NUE_FALSE; }
NUE_API uint32_t NUE_CALL nue_perf_change_count(nue_perf g) { return g ? g->changes.load() : 0; }

}  // extern "C"
