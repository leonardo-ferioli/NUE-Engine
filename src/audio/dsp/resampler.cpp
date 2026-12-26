// Windowed-sinc polyphase resampler. The design follows the usual structure of libsamplerate / the Speex resampler (a sinc kernel with a
// Kaiser window sampled at a number of fractional phases, linear interpolation between phases, a fixed-point read position so that long
// streams do not drift); the code is our own. Kernel length and Kaiser beta come from the standard Kaiser design formulas.
#include "nue/audio_dsp.h"
#include "dsp/common.hpp"
#include "simd4.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <new>
#include <vector>

using nuea::kPiD;

namespace {

struct Design { double atten_db; double passband; uint32_t phases; };
const Design kDesigns[4] = {{60.0, 0.80, 128}, {80.0, 0.85, 256}, {100.0, 0.90, 512}, {120.0, 0.94, 1024}};

double bessel_i0(double x) {
    double sum = 1.0, term = 1.0;
    const double q = x * x * 0.25;
    for (int k = 1; k < 60; ++k) {
        term *= q / (double(k) * double(k));
        sum += term;
        if (term < sum * 1e-18) break;
    }
    return sum;
}

double kaiser_beta(double a) {
    if (a > 50.0) return 0.1102 * (a - 8.7);
    if (a >= 21.0) return 0.5842 * std::pow(a - 21.0, 0.4) + 0.07886 * (a - 21.0);
    return 0.0;
}

using namespace nuea;

float sum_of(f32x4 a) { float t[4]; v_store(t, a); return (t[0] + t[2]) + (t[1] + t[3]); }

// One output frame: the filter between the phases r0 and r0 + taps, at mu, applied to `taps` frames from x.
void filter_mono(const float* r0, uint32_t taps, float mu, const float* x, float* out) {
    const float* r1 = r0 + taps;
    const f32x4 m = v_set1(mu);
    f32x4 a = v_set1(0.0f), b = a;
    uint32_t j = 0;
    for (; j + 8 <= taps; j += 8) {
        const f32x4 p = v_load(r0 + j), q = v_load(r0 + j + 4);
        a = v_madd(a, v_madd(p, v_sub(v_load(r1 + j), p), m), v_load(x + j));
        b = v_madd(b, v_madd(q, v_sub(v_load(r1 + j + 4), q), m), v_load(x + j + 4));
    }
    float s = sum_of(v_add(a, b));
    for (; j < taps; ++j) s += (r0[j] + (r1[j] - r0[j]) * mu) * x[j];
    out[0] = s;
}
void filter_stereo(const float* r0, uint32_t taps, float mu, const float* x, float* out) {
    const float* r1 = r0 + taps;
    const f32x4 m = v_set1(mu);
    f32x4 a = v_set1(0.0f), b = a, c = a, d = a;                   // left and right alternate in all of them
    uint32_t j = 0;
    for (; j + 8 <= taps; j += 8) {
        const f32x4 p = v_load(r0 + j), q = v_load(r0 + j + 4);
        const f32x4 f = v_madd(p, v_sub(v_load(r1 + j), p), m), g = v_madd(q, v_sub(v_load(r1 + j + 4), q), m);
        a = v_madd(a, v_twice_lo(f), v_load(x + 2 * j)); b = v_madd(b, v_twice_hi(f), v_load(x + 2 * j + 4));
        c = v_madd(c, v_twice_lo(g), v_load(x + 2 * j + 8)); d = v_madd(d, v_twice_hi(g), v_load(x + 2 * j + 12));
    }
    float t[4];
    v_store(t, v_add(v_add(a, b), v_add(c, d)));
    float l = t[0] + t[2], r = t[1] + t[3];
    for (; j < taps; ++j) { const float f = r0[j] + (r1[j] - r0[j]) * mu; l += f * x[2 * j]; r += f * x[2 * j + 1]; }
    out[0] = l; out[1] = r;
}
void filter_any(const float* r0, uint32_t taps, float mu, const float* x, uint32_t ch, float* out) {
    const float* r1 = r0 + taps;
    uint32_t c = 0;
    for (; c + 4 <= ch; c += 4) {                                  // four channels at a time
        f32x4 a = v_set1(0.0f);
        for (uint32_t j = 0; j < taps; ++j) a = v_madd(a, v_set1(r0[j] + (r1[j] - r0[j]) * mu), v_load(x + size_t(j) * ch + c));
        v_store(out + c, a);
    }
    for (; c < ch; ++c) {
        float s = 0;
        for (uint32_t j = 0; j < taps; ++j) s += (r0[j] + (r1[j] - r0[j]) * mu) * x[size_t(j) * ch + c];
        out[c] = s;
    }
}

}  // namespace

struct nue_resampler_s {
    uint32_t ch = 1;
    nue_resample_quality quality = NUE_RESAMPLE_HIGH;
    double in_rate = 1, out_rate = 1;
    // design (depends on the quality and on the cut-off class min(1, out/in))
    double design_ratio = 1;
    uint32_t taps = 0, half = 0, phases = 0, keep_half = 0;      // keep_half: history kept = the longest filter any quality would need, so that a switch up has data
    std::vector<float> table;               // (phases + 1) rows of `taps`
    uint64_t step = 0;                      // input frames per output frame, Q32
    uint64_t pos = 0;                       // position of the next output sample in `buf`, Q32 (integer part = frame index)
    std::vector<float> buf;                 // history + pending input, interleaved
    uint64_t buf_frames = 0;

    void design(double lo_ratio) {          // lo_ratio = min(1, out_rate / in_rate)
        const Design& d = kDesigns[quality];
        const double delta_f = 0.5 * (1.0 - d.passband);                         // transition width in cycles / sample of the LOWER rate
        double t_low = (d.atten_db - 7.95) / (14.36 * delta_f);                   // taps at the lower rate
        uint32_t t_in = uint32_t(std::ceil(t_low / lo_ratio));
        t_in += t_in & 1;                                                        // even
        uint32_t ph = d.phases;
        while (size_t(ph + 1) * t_in * sizeof(float) > size_t(24) * 1024 * 1024 && ph > 32) ph /= 2;
        taps = t_in; half = t_in / 2; phases = ph;
        {   const Design& best = kDesigns[NUE_RESAMPLE_BEST];
            uint32_t tb = uint32_t(std::ceil(((best.atten_db - 7.95) / (14.36 * 0.5 * (1.0 - best.passband))) / lo_ratio));
            tb += tb & 1;
            keep_half = std::max(half, tb / 2); }
        design_ratio = lo_ratio;
        const double fc = (0.5 - delta_f * 0.5) * lo_ratio;                      // cut-off in cycles per input sample
        const double beta = kaiser_beta(d.atten_db);
        const double i0b = bessel_i0(beta);
        table.assign(size_t(phases + 1) * taps, 0.0f);
        for (uint32_t p = 0; p <= phases; ++p) {
            const double f = double(p) / double(phases);
            std::vector<double> row(taps);
            double sum = 0;
            for (uint32_t j = 0; j < taps; ++j) {
                const double x = f + double(half) - 1.0 - double(j);              // distance from the output instant, in input samples
                const double r = x / double(half);
                double w = 0.0;
                if (std::fabs(r) < 1.0) w = bessel_i0(beta * std::sqrt(1.0 - r * r)) / i0b;
                const double a = 2.0 * kPiD * fc * x;
                const double s = std::fabs(a) < 1e-12 ? 1.0 : std::sin(a) / a;
                row[j] = 2.0 * fc * s * w;
                sum += row[j];
            }
            for (uint32_t j = 0; j < taps; ++j) table[size_t(p) * taps + j] = float(row[j] / sum);       // unity gain at DC for every phase
        }
    }
    void set_step() {
        const double s = in_rate / out_rate;
        step = uint64_t(s * 4294967296.0 + 0.5);
    }
    void reset_state() {
        buf.assign(size_t(half - 1) * ch, 0.0f);          // zero history: the first output (time 0) sees silence before the signal
        buf_frames = half - 1;
        pos = uint64_t(half - 1) << 32;
    }
};

// A filter longer than the history we hold (start of a stream): pad the front with silence.
static void ensure_history(nue_resampler_s* r) {
    const uint64_t have = r->pos >> 32, need = r->half - 1;
    if (have >= need) return;
    const uint64_t extra = need - have;
    r->buf.insert(r->buf.begin(), size_t(extra) * r->ch, 0.0f);
    r->buf_frames += extra;
    r->pos += extra << 32;
}

extern "C" {

NUE_API nue_result NUE_CALL nue_resampler_create(uint32_t channels, double in_rate, double out_rate, nue_resample_quality quality, nue_resampler* out) {
    if (!out || channels == 0 || channels > 64 || !(in_rate > 0) || !(out_rate > 0) || quality < NUE_RESAMPLE_FAST || quality > NUE_RESAMPLE_BEST) return NUE_ERR_INVALID_ARGUMENT;
    if (in_rate / out_rate > 1024.0 || out_rate / in_rate > 1024.0) return NUE_ERR_INVALID_ARGUMENT;
    auto* r = new (std::nothrow) nue_resampler_s();
    if (!r) return NUE_ERR_OUT_OF_MEMORY;
    r->ch = channels; r->quality = quality; r->in_rate = in_rate; r->out_rate = out_rate;
    r->design(std::min(1.0, out_rate / in_rate));
    r->set_step();
    r->reset_state();
    *out = r;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_resampler_destroy(nue_resampler r) { delete r; }
NUE_API void NUE_CALL nue_resampler_reset(nue_resampler r) { if (r) r->reset_state(); }

NUE_API nue_result NUE_CALL nue_resampler_set_quality(nue_resampler r, nue_resample_quality quality) {
    if (!r || quality < NUE_RESAMPLE_FAST || quality > NUE_RESAMPLE_BEST) return NUE_ERR_INVALID_ARGUMENT;
    if (quality == r->quality) return NUE_OK;
    const uint32_t old_half = r->half;
    r->quality = quality;
    r->design(std::min(1.0, r->out_rate / r->in_rate));
    (void)old_half;
    ensure_history(r);
    return NUE_OK;
}

NUE_API uint64_t NUE_CALL nue_resampler_memory_bytes(uint32_t channels, double in_rate, double out_rate, nue_resample_quality quality) {
    if (quality < NUE_RESAMPLE_FAST || quality > NUE_RESAMPLE_BEST || !(in_rate > 0) || !(out_rate > 0)) return 0;
    const Design& d = kDesigns[quality];
    const double lo = std::min(1.0, out_rate / in_rate);
    const double delta_f = 0.5 * (1.0 - d.passband);
    uint64_t taps = uint64_t(std::ceil(((d.atten_db - 7.95) / (14.36 * delta_f)) / lo));
    taps += taps & 1;
    uint64_t ph = d.phases;
    while ((ph + 1) * taps * sizeof(float) > uint64_t(24) * 1024 * 1024 && ph > 32) ph /= 2;
    return (ph + 1) * taps * sizeof(float) + (taps + 4096) * channels * sizeof(float) + sizeof(nue_resampler_s);
}

NUE_API nue_result NUE_CALL nue_resampler_set_rates(nue_resampler r, double in_rate, double out_rate) {
    if (!r || !(in_rate > 0) || !(out_rate > 0) || in_rate / out_rate > 1024.0 || out_rate / in_rate > 1024.0) return NUE_ERR_INVALID_ARGUMENT;
    r->in_rate = in_rate; r->out_rate = out_rate;
    const double lo = std::min(1.0, out_rate / in_rate);
    if (std::fabs(lo - r->design_ratio) > 0.02 * r->design_ratio) {
        const uint32_t old_half = r->half;
        r->design(lo);
        (void)old_half;
        ensure_history(r);
    }
    r->set_step();
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_resampler_process(nue_resampler r, const float* in, uint32_t in_frames, uint32_t* in_used, float* out, uint32_t out_cap, uint32_t* out_frames) {
    if (!r || (!in && in_frames) || (!out && out_cap)) return NUE_ERR_INVALID_ARGUMENT;
    const uint32_t ch = r->ch, taps = r->taps, half = r->half;
    uint32_t used = 0, made = 0;
    while (made < out_cap) {
        // output at `idx` needs frames idx - half + 1 .. idx + half
        if ((r->pos >> 32) + half >= r->buf_frames) {
            if (used >= in_frames) break;
            const uint32_t chunk = std::min<uint32_t>(in_frames - used, 2048);
            r->buf.insert(r->buf.end(), in + size_t(used) * ch, in + size_t(used + chunk) * ch);
            r->buf_frames += chunk; used += chunk;
            continue;
        }
        // as many frames as the input lasts
        const uint64_t last = (r->buf_frames - half) << 32, step = r->step, phases = r->phases;
        const float *table = r->table.data(), *buf = r->buf.data();
        uint64_t pos = r->pos;
        for (; made < out_cap && pos < last; ++made, pos += step) {
            const uint64_t phase = (pos & 0xFFFFFFFFull) * phases;
            const float mu = float(int64_t(phase & 0xFFFFFFFFull)) * (1.0f / 4294967296.0f);
            const float* r0 = table + size_t(phase >> 32) * taps;
            const float* x = buf + size_t((pos >> 32) - (half - 1)) * ch;
            float* to = out + size_t(made) * ch;
            if (ch == 2) filter_stereo(r0, taps, mu, x, to);
            else if (ch == 1) filter_mono(r0, taps, mu, x, to);
            else filter_any(r0, taps, mu, x, ch, to);
        }
        r->pos = pos;
        // drop frames that can no longer be needed (keep the history window)
        const uint64_t keep_from = (pos >> 32) > r->keep_half ? (pos >> 32) - (r->keep_half - 1) : 0;
        if (keep_from > 4096) {
            r->buf.erase(r->buf.begin(), r->buf.begin() + size_t(keep_from) * ch);
            r->buf_frames -= keep_from;
            r->pos -= keep_from << 32;
        }
    }
    if (in_used) *in_used = used;
    if (out_frames) *out_frames = made;
    return NUE_OK;
}

NUE_API uint32_t NUE_CALL nue_resampler_flush(nue_resampler r, float* out, uint32_t out_cap) {
    if (!r || !out) return 0;
    // push enough silence to finish every output whose window reaches into the signal's tail
    std::vector<float> zeros(size_t(r->half) * r->ch, 0.0f);
    uint32_t used = 0, made = 0;
    nue_resampler_process(r, zeros.data(), r->half, &used, out, out_cap, &made);
    return made;
}

NUE_API uint32_t NUE_CALL nue_resampler_latency_frames(nue_resampler r) { return r ? r->half : 0; }

NUE_API uint32_t NUE_CALL nue_resampler_output_frames_for(nue_resampler r, uint32_t in_frames) {
    if (!r) return 0;
    return uint32_t(double(in_frames) * r->out_rate / r->in_rate + 2.0);
}

NUE_API uint32_t NUE_CALL nue_resample_buffer(const float* in, uint32_t in_frames, uint32_t channels, double in_rate, double out_rate,
                                              nue_resample_quality quality, float* out, uint32_t out_cap) {
    if (!in || !out || !in_frames || !out_cap) return 0;
    nue_resampler r = nullptr;
    if (NUE_FAILED(nue_resampler_create(channels, in_rate, out_rate, quality, &r))) return 0;
    const uint32_t want = uint32_t(std::min<double>(std::floor(double(in_frames) * out_rate / in_rate + 0.5), double(out_cap)));
    uint32_t used = 0, made = 0;
    nue_resampler_process(r, in, in_frames, &used, out, want, &made);
    if (made < want) {                                                      // finish with the filter tail (silence after the end of the signal)
        std::vector<float> zeros(size_t(r->half + 2) * channels, 0.0f);
        uint32_t u2 = 0, m2 = 0;
        nue_resampler_process(r, zeros.data(), r->half + 2, &u2, out + size_t(made) * channels, want - made, &m2);
        made += m2;
    }
    nue_resampler_destroy(r);
    return made;
}

}  // extern "C"
