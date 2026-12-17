// Engine sound synthesis (additive firing harmonics + intake noise + turbo whine), the recorded sweep player, haptics from audio and the latency tracker.
// All own code. The engine model: a four stroke engine with N cylinders fires N/2 times per revolution, so the fundamental is rpm / 60 * N / 2 Hz and the
// exhaust note is a harmonic series of it whose upper harmonics fade with a rate that depends on the exhaust brightness and on the load.
#include "nue/audio_fx.h"
#include "dsp/common.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

using nuea::clampf;
using nuea::kPi;

namespace {

struct Lcg {
    uint32_t s;
    explicit Lcg(uint32_t seed = 1) : s(seed * 2654435761u + 0x9E3779B9u) {}
    float next() { s = s * 1664525u + 1013904223u; return float(int32_t(s)) * (1.0f / 2147483648.0f); }       // -1..1
    float next01() { return 0.5f + 0.5f * next(); }
};

struct SineTable {
    static constexpr int N = 4096;
    float t[N + 1];
    SineTable() { for (int i = 0; i <= N; ++i) t[i] = float(std::sin(2.0 * nuea::kPiD * i / N)); }
    float at(double phase01) const {                                 // phase in cycles
        const double x = (phase01 - std::floor(phase01)) * N;
        const int i = int(x);
        const float f = float(x - i);
        return t[i] + (t[i + 1] - t[i]) * f;
    }
};
const SineTable& sine_table() { static const SineTable s; return s; }

}  // namespace

// ---------------------------------------------------------------------------------------------------------------- engine synth

struct nue_engine_synth_s {
    nue_engine_synth_desc d;
    std::atomic<float> t_rpm{850}, t_thr{0}, t_boost{0};
    std::atomic<int> t_limiter{0};
    float rpm, thr, boost;
    double phase = 0, sub_phase = 0, turbo_phase = 0;
    float jitter_gain = 1.0f, jitter_target = 1.0f;
    Lcg rng;
    float body_lp = 0, noise_bp1 = 0, noise_bp2 = 0;
    float limiter_phase = 0;
    float hz_now = 0;
    float glide_a;

    explicit nue_engine_synth_s(const nue_engine_synth_desc& desc) : d(desc), rng(desc.seed), glide_a(1.0f - std::exp(-1.0f / (0.02f * float(desc.sample_rate)))) {
        rpm = d.idle_rpm; thr = 0; boost = 0;
        t_rpm.store(d.idle_rpm);
    }
};

extern "C" {

NUE_API void NUE_CALL nue_engine_synth_desc_default(nue_engine_synth_desc* d) {
    std::memset(d, 0, sizeof(*d));
    d->struct_size = sizeof(*d);
    d->sample_rate = 48000; d->cylinders = 4; d->idle_rpm = 850; d->redline_rpm = 7000;
    d->roughness = 0.25f; d->brightness = 0.5f; d->intake_noise = 0.3f; d->turbo = 0.0f; d->seed = 1;
}

NUE_API nue_result NUE_CALL nue_engine_synth_create(const nue_engine_synth_desc* d, nue_engine_synth* out) {
    if (!d || !out || d->sample_rate < 8000 || d->cylinders < 1 || d->cylinders > 12 || !(d->idle_rpm > 100) || !(d->redline_rpm > d->idle_rpm)) return NUE_ERR_INVALID_ARGUMENT;
    auto* e = new (std::nothrow) nue_engine_synth_s(*d);
    if (!e) return NUE_ERR_OUT_OF_MEMORY;
    *out = e;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_engine_synth_destroy(nue_engine_synth e) { delete e; }

NUE_API nue_result NUE_CALL nue_engine_synth_set_state(nue_engine_synth e, const nue_engine_state* s) {
    if (!e || !s) return NUE_ERR_INVALID_ARGUMENT;
    e->t_rpm.store(clampf(s->rpm, 100.0f, 30000.0f), std::memory_order_relaxed);
    e->t_thr.store(clampf(s->throttle, 0.0f, 1.0f), std::memory_order_relaxed);
    e->t_boost.store(clampf(s->boost, 0.0f, 1.0f), std::memory_order_relaxed);
    e->t_limiter.store(s->limiter ? 1 : 0, std::memory_order_relaxed);
    return NUE_OK;
}

NUE_API float NUE_CALL nue_engine_synth_firing_hz(nue_engine_synth e) { return e ? e->hz_now : 0.0f; }

NUE_API void NUE_CALL nue_engine_synth_render(nue_engine_synth e, float* out, uint32_t frames) {
    if (!e || !out) return;
    const SineTable& tab = sine_table();
    const double sr = double(e->d.sample_rate);
    const float t_rpm = e->t_rpm.load(std::memory_order_relaxed), t_thr = e->t_thr.load(std::memory_order_relaxed), t_boost = e->t_boost.load(std::memory_order_relaxed);
    const bool cut = e->t_limiter.load(std::memory_order_relaxed) != 0;
    const float a = e->glide_a;
    const float bright = clampf(e->d.brightness, 0.0f, 1.0f), rough = clampf(e->d.roughness, 0.0f, 1.0f);
    const float noise_lvl = clampf(e->d.intake_noise, 0.0f, 1.0f), turbo = clampf(e->d.turbo, 0.0f, 1.0f);
    const double cyl_factor = double(e->d.cylinders) * 0.5;
    for (uint32_t i = 0; i < frames; ++i) {
        e->rpm += a * (t_rpm - e->rpm);
        e->thr += a * (t_thr - e->thr);
        e->boost += 0.15f * a * (t_boost - e->boost);                       // the turbo spools slowly
        const double f0 = double(e->rpm) / 60.0 * cyl_factor;
        e->hz_now = float(f0);
        const double dphase = f0 / sr;
        const double prev = e->phase;
        e->phase += dphase;
        if (e->phase >= 1.0) {                                               // a new firing: pick its strength
            e->phase -= 1.0;
            e->jitter_target = 1.0f + rough * 0.45f * e->rng.next() * (1.0f - 0.6f * e->thr);       // idle is lumpier than a loaded engine
        }
        (void)prev;
        e->jitter_gain += 0.01f * (e->jitter_target - e->jitter_gain);
        // harmonic series of the firing frequency, up to 0.45 of the sample rate
        const float decay = (0.60f - 0.42f * bright) * (1.0f - 0.40f * e->thr);       // per harmonic, in nepers
        const int max_h = std::min(28, int(0.45 * sr / std::max(f0, 1.0)));
        float sum = 0, norm = 0;
        float amp = 1.0f;
        const float k = std::exp(-decay);
        for (int h = 1; h <= max_h; ++h) {
            sum += amp * tab.at(e->phase * double(h) + 0.17 * h * h * 0.01);
            norm += amp;
            amp *= k;
        }
        float v = norm > 0 ? sum / norm : 0.0f;
        // half-order component (a cylinder that fires a little differently): the rumble of an uneven idle
        e->sub_phase += 0.5 * dphase;
        if (e->sub_phase >= 1.0) e->sub_phase -= 1.0;
        v += rough * 0.18f * tab.at(e->sub_phase) * (1.0f - 0.5f * e->thr);
        v *= e->jitter_gain;
        // body resonance: low-pass that opens with the load
        const float cut_hz = 700.0f + 2200.0f * e->thr + 600.0f * bright;
        const float lp_a = 1.0f - std::exp(-2.0f * kPi * cut_hz / float(sr));
        e->body_lp += lp_a * (v - e->body_lp);
        float y = 0.35f * v + 0.65f * e->body_lp;
        y *= 0.55f + 0.45f * e->thr;
        // intake / exhaust hiss: band limited noise that grows with load and revs
        const float revs = clampf((e->rpm - e->d.idle_rpm) / (e->d.redline_rpm - e->d.idle_rpm), 0.0f, 1.2f);
        const float n = e->rng.next();
        e->noise_bp1 += 0.12f * (n - e->noise_bp1);
        e->noise_bp2 += 0.012f * (e->noise_bp1 - e->noise_bp2);
        y += (e->noise_bp1 - e->noise_bp2) * noise_lvl * (0.04f + 0.55f * e->thr * revs * revs);
        // turbo whine
        if (turbo > 0.0f && e->boost > 0.001f) {
            const double tf = 2500.0 + 9000.0 * double(e->boost) * (0.5 + 0.5 * double(revs));
            e->turbo_phase += tf / sr;
            if (e->turbo_phase >= 1.0) e->turbo_phase -= 1.0;
            y += 0.09f * turbo * e->boost * e->boost * tab.at(e->turbo_phase) + 0.03f * turbo * e->boost * e->boost * tab.at(e->turbo_phase * 2.0);
        }
        // rev limiter: the fuel cut chops the note at about 14 Hz
        if (cut) {
            e->limiter_phase += float(14.0 / sr);
            if (e->limiter_phase >= 1.0f) e->limiter_phase -= 1.0f;
            y *= e->limiter_phase < 0.55f ? 1.0f : 0.12f;
        }
        y *= 0.9f;
        out[i] = y / (1.0f + std::fabs(y) * 0.5f);                            // soft limit: never beyond +-2, in practice +-1
    }
}

}  // extern "C"

// ---------------------------------------------------------------------------------------------------------------- sweep player

struct nue_engine_sweep_s {
    std::vector<float> pcm;
    std::vector<uint32_t> rpm_pos, grain;
    float rpm_min = 0, rpm_max = 0;
    double src_per_out = 1.0;                // source samples per output sample at ratio 1
    struct Voice { bool active = false; double pos = 0; uint32_t start = 0, end = 0; double ratio = 1; uint32_t grain_index = 0; };
    Voice a, b;
    float fade = 1.0f;                        // 0..1 progress of the cross-fade a -> b
    bool fading = false;
    uint32_t sr_out = 0;

    float rpm_of_index(size_t i) const { return rpm_min + (rpm_max - rpm_min) * float(i) / float(rpm_pos.size() - 1); }
    double position_of_rpm(float rpm) const {
        const float t = clampf((rpm - rpm_min) / (rpm_max - rpm_min), 0.0f, 1.0f) * float(rpm_pos.size() - 1);
        const size_t i = std::min<size_t>(size_t(t), rpm_pos.size() - 2);
        const float f = t - float(i);
        return double(rpm_pos[i]) + (double(rpm_pos[i + 1]) - double(rpm_pos[i])) * double(f);
    }
    float rpm_of_position(double pos) const {
        // rpm_pos is monotonic (ascending or descending): find the segment that contains pos
        const bool asc = rpm_pos.back() >= rpm_pos.front();
        size_t lo = 0, hi = rpm_pos.size() - 1;
        while (hi - lo > 1) {
            const size_t mid = (lo + hi) / 2;
            const bool right = asc ? double(rpm_pos[mid]) <= pos : double(rpm_pos[mid]) >= pos;
            if (right) lo = mid; else hi = mid;
        }
        const double p0 = double(rpm_pos[lo]), p1 = double(rpm_pos[lo + 1]);
        const double f = p1 != p0 ? clampf(float((pos - p0) / (p1 - p0)), 0.0f, 1.0f) : 0.0;
        return rpm_of_index(lo) + float(f) * (rpm_of_index(lo + 1) - rpm_of_index(lo));
    }
    float read(double pos) const {
        if (pos < 0) pos = 0;
        const size_t i = size_t(pos);
        if (i + 1 >= pcm.size()) return pcm.empty() ? 0.0f : pcm.back();
        const float f = float(pos - double(i));
        return pcm[i] + (pcm[i + 1] - pcm[i]) * f;
    }
    float voice_sample(Voice& v) const {
        const uint32_t len = v.end - v.start;
        const uint32_t xf = std::min<uint32_t>(len / 4, 64);
        float s = read(v.pos);
        if (xf && v.pos >= double(v.end - xf)) {                              // loop cross-fade: blend with the continuation one loop earlier
            const float t = float((v.pos - double(v.end - xf)) / double(xf));
            s = s * (1.0f - t) + read(v.pos - double(len)) * t;
        }
        v.pos += v.ratio;
        if (v.pos >= double(v.end)) v.pos -= double(len);
        return s;
    }
    uint32_t pick_grain(double pos) const {
        size_t lo = 0, hi = grain.size() - 1;
        while (hi - lo > 1) { const size_t mid = (lo + hi) / 2; if (double(grain[mid]) <= pos) lo = mid; else hi = mid; }
        return uint32_t(lo);
    }
};

extern "C" {

NUE_API nue_result NUE_CALL nue_engine_sweep_create(const nue_engine_sweep_desc* d, nue_engine_sweep* out) {
    if (!d || !out || !d->pcm || d->frames < 64 || d->sample_rate < 8000 || d->rpm_count < 2 || !d->rpm_pos || d->grain_count < 2 || !d->grain || !(d->rpm_max > d->rpm_min)) return NUE_ERR_INVALID_ARGUMENT;
    for (uint32_t i = 1; i < d->grain_count; ++i) if (d->grain[i] <= d->grain[i - 1] || d->grain[i] > d->frames) return NUE_ERR_INVALID_ARGUMENT;
    for (uint32_t i = 0; i < d->rpm_count; ++i) if (d->rpm_pos[i] >= d->frames) return NUE_ERR_INVALID_ARGUMENT;
    auto* e = new (std::nothrow) nue_engine_sweep_s();
    if (!e) return NUE_ERR_OUT_OF_MEMORY;
    e->pcm.assign(d->pcm, d->pcm + d->frames);
    e->rpm_pos.assign(d->rpm_pos, d->rpm_pos + d->rpm_count);
    // grains shorter than 20 ms are merged with their neighbours so that the loop is long enough to hide the seam
    const uint32_t min_len = d->sample_rate / 50;
    e->grain.push_back(d->grain[0]);
    for (uint32_t i = 1; i < d->grain_count; ++i) if (d->grain[i] - e->grain.back() >= min_len || i + 1 == d->grain_count) e->grain.push_back(d->grain[i]);
    if (e->grain.size() < 2) e->grain = {d->grain[0], d->grain[d->grain_count - 1]};
    e->rpm_min = d->rpm_min; e->rpm_max = d->rpm_max;
    e->sr_out = d->output_rate ? d->output_rate : d->sample_rate;
    e->src_per_out = double(d->sample_rate) / double(e->sr_out);
    *out = e;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_engine_sweep_destroy(nue_engine_sweep e) { delete e; }

NUE_API void NUE_CALL nue_engine_sweep_render(nue_engine_sweep e, float rpm, float* out, uint32_t frames) {
    if (!e || !out) return;
    rpm = clampf(rpm, e->rpm_min, e->rpm_max);
    const double want_pos = e->position_of_rpm(rpm);
    const uint32_t gi = e->pick_grain(want_pos);
    const bool in_range = want_pos >= double(e->grain.front()) && want_pos < double(e->grain.back());
    const uint32_t gidx = in_range ? gi : (want_pos < double(e->grain.front()) ? 0u : uint32_t(e->grain.size() - 2));
    auto make_voice = [&](uint32_t g, nue_engine_sweep_s::Voice& v) {
        v.active = true; v.grain_index = g; v.start = e->grain[g]; v.end = e->grain[g + 1];
        v.pos = double(v.start) + double(v.end - v.start) * 0.5;                  // enter in the middle, away from the seam
    };
    if (!e->a.active) make_voice(gidx, e->a);
    if (!e->fading && e->a.grain_index != gidx) {                                 // the rpm moved into another grain: fade to it, starting at the matching phase
        make_voice(gidx, e->b);
        const double len_a = double(e->a.end - e->a.start), len_b = double(e->b.end - e->b.start);
        e->b.pos = double(e->b.start) + (e->a.pos - double(e->a.start)) / len_a * len_b;
        e->fading = true; e->fade = 0.0f;
    }
    const float grain_rpm_a = e->rpm_of_position(0.5 * (double(e->a.start) + double(e->a.end)));
    e->a.ratio = double(rpm / std::max(grain_rpm_a, 1.0f)) * e->src_per_out;
    if (e->fading) {
        const float grain_rpm_b = e->rpm_of_position(0.5 * (double(e->b.start) + double(e->b.end)));
        e->b.ratio = double(rpm / std::max(grain_rpm_b, 1.0f)) * e->src_per_out;
    }
    const float step = 1.0f / (0.02f * float(e->sr_out));                          // 20 ms cross-fade
    for (uint32_t i = 0; i < frames; ++i) {
        float s = e->voice_sample(e->a);
        if (e->fading) {
            const float sb = e->voice_sample(e->b);
            const float t = e->fade;
            s = s * std::cos(t * 0.5f * kPi) + sb * std::sin(t * 0.5f * kPi);     // equal power
            e->fade += step;
            if (e->fade >= 1.0f) { e->a = e->b; e->b.active = false; e->fading = false; e->fade = 1.0f; }
        }
        out[i] = s;
    }
}

}  // extern "C"

// ---------------------------------------------------------------------------------------------------------------- haptics

struct nue_haptics_s {
    float rate;
    float lp1 = 0, lp2 = 0, hp_lp = 0, hp_lp2 = 0;
    float env_low = 0, env_high = 0;
    float g_low = 1.0f, g_high = 1.0f;
    float a_low, a_hp, att_low, rel_low, att_high, rel_high;
};

extern "C" {

NUE_API nue_result NUE_CALL nue_haptics_create(uint32_t rate, nue_haptics* out) {
    if (!out || rate < 8000) return NUE_ERR_INVALID_ARGUMENT;
    auto* h = new (std::nothrow) nue_haptics_s();
    if (!h) return NUE_ERR_OUT_OF_MEMORY;
    h->rate = float(rate);
    h->a_low = 1.0f - std::exp(-2.0f * kPi * 150.0f / h->rate);
    h->a_hp = 1.0f - std::exp(-2.0f * kPi * 800.0f / h->rate);
    auto coef = [&](float ms) { return 1.0f - std::exp(-1.0f / (0.001f * ms * h->rate)); };
    h->att_low = coef(8.0f); h->rel_low = coef(90.0f); h->att_high = coef(3.0f); h->rel_high = coef(45.0f);
    *out = h;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_haptics_destroy(nue_haptics h) { delete h; }

NUE_API void NUE_CALL nue_haptics_reset(nue_haptics h) { if (h) { h->lp1 = h->lp2 = h->hp_lp = h->hp_lp2 = h->env_low = h->env_high = 0; } }

NUE_API nue_result NUE_CALL nue_haptics_set_gain(nue_haptics h, float lo, float hi) {
    if (!h || lo < 0 || hi < 0) return NUE_ERR_INVALID_ARGUMENT;
    h->g_low = lo; h->g_high = hi;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_haptics_process(nue_haptics h, const float* x, uint32_t frames, uint32_t channels, nue_haptics_out* out) {
    if (!h || !out || (!x && frames) || channels == 0) return NUE_ERR_INVALID_ARGUMENT;
    float peak = 0;
    const float inv = 1.0f / float(channels);
    for (uint32_t f = 0; f < frames; ++f) {
        float m = 0;
        for (uint32_t c = 0; c < channels; ++c) { m += x[size_t(f) * channels + c]; peak = std::max(peak, std::fabs(x[size_t(f) * channels + c])); }
        m *= inv;
        h->lp1 += h->a_low * (m - h->lp1);                       // two poles at 150 Hz: the rumble band
        h->lp2 += h->a_low * (h->lp1 - h->lp2);
        h->hp_lp += h->a_hp * (m - h->hp_lp);
        const float hp1 = m - h->hp_lp;
        h->hp_lp2 += h->a_hp * (hp1 - h->hp_lp2);
        const float high = hp1 - h->hp_lp2;                      // everything above ~800 Hz, two poles
        const float el = std::fabs(h->lp2), eh = std::fabs(high);
        h->env_low += (el > h->env_low ? h->att_low : h->rel_low) * (el - h->env_low);
        h->env_high += (eh > h->env_high ? h->att_high : h->rel_high) * (eh - h->env_high);
    }
    NUE_STRUCT_INIT(out);
    out->low_motor = clampf(h->env_low * 3.2f * h->g_low, 0.0f, 1.0f);
    out->high_motor = clampf(h->env_high * 4.5f * h->g_high, 0.0f, 1.0f);
    out->peak = clampf(peak, 0.0f, 1.0f);
    return NUE_OK;
}

}  // extern "C"

// ---------------------------------------------------------------------------------------------------------------- latency tracker

struct nue_latency_tracker_s {
    std::vector<float> win;
    uint32_t capacity, count = 0, head = 0;
    float jump_ms;
    bool changed = false;
    float smoothed = 0, jitter = 0;
    uint32_t total = 0;
    void recompute() {
        std::vector<float> v(win.begin(), win.begin() + count);
        std::sort(v.begin(), v.end());
        smoothed = v[count / 2];
        jitter = v.back() - v.front();
    }
};

extern "C" {

NUE_API nue_latency_class NUE_CALL nue_latency_classify(float ms) {
    return ms < 50.0f ? NUE_LATENCY_WIRED : (ms < 120.0f ? NUE_LATENCY_WIRELESS_LOW : (ms < 250.0f ? NUE_LATENCY_WIRELESS : NUE_LATENCY_WIRELESS_HIGH));
}

NUE_API nue_result NUE_CALL nue_latency_tracker_create(uint32_t window, float jump_ms, nue_latency_tracker* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    auto* t = new (std::nothrow) nue_latency_tracker_s();
    if (!t) return NUE_ERR_OUT_OF_MEMORY;
    t->capacity = window ? std::min<uint32_t>(window, 256) : 16;
    t->jump_ms = jump_ms > 0 ? jump_ms : 25.0f;
    t->win.assign(t->capacity, 0.0f);
    *out = t;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_latency_tracker_destroy(nue_latency_tracker t) { delete t; }

NUE_API void NUE_CALL nue_latency_tracker_add(nue_latency_tracker t, float ms) {
    if (!t || !(ms >= 0.0f) || ms > 10000.0f) return;
    ++t->total;
    // route detection: compare with the median; a jump confirmed by the previous sample as well resets the window
    const float prev = t->count ? t->win[(t->head + t->capacity - 1) % t->capacity] : ms;
    if (t->count >= 3 && std::fabs(ms - t->smoothed) > t->jump_ms && std::fabs(prev - t->smoothed) > t->jump_ms && std::fabs(ms - prev) <= t->jump_ms) {
        t->count = 0; t->head = 0;
        t->changed = true;
        t->win[0] = prev;                                          // keep the confirming sample
        t->head = 1; t->count = 1;
    }
    t->win[t->head] = ms;
    t->head = (t->head + 1) % t->capacity;
    if (t->count < t->capacity) ++t->count;
    t->recompute();
}

NUE_API nue_result NUE_CALL nue_latency_tracker_add_stream(nue_latency_tracker t, nue_audio_stream stream) {
    if (!t || !stream) return NUE_ERR_INVALID_ARGUMENT;
    nue_audio_latency l;
    NUE_STRUCT_INIT(&l);
    nue_result r = nue_audio_stream_get_latency(stream, &l);
    if (NUE_FAILED(r)) return r;
    nue_latency_tracker_add(t, float(double(l.total_latency_ns) / 1e6));
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_latency_tracker_get(nue_latency_tracker t, nue_latency_info* out) {
    if (!t || !out) return NUE_ERR_INVALID_ARGUMENT;
    NUE_STRUCT_INIT(out);
    out->smoothed_ms = t->smoothed;
    out->jitter_ms = t->jitter;
    out->cls = nue_latency_classify(t->smoothed);
    out->route_changed = t->changed ? NUE_TRUE : NUE_FALSE;
    t->changed = false;
    out->video_delay_ms = t->smoothed > 40.0f ? t->smoothed - 20.0f : 0.0f;            // the display adds about 20 ms of its own
    out->samples = t->count;
    return NUE_OK;
}

}  // extern "C"
