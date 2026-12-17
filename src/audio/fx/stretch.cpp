// Time stretch and pitch shift: a C wrapper around signalsmith-stretch (MIT, src/audio/third_party/signalsmith). The random engine is seeded with a fixed
// value so the output is the same on every run.
#include "nue/audio_fx.h"

#include "signalsmith-stretch.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

struct nue_stretch_s {
    signalsmith::stretch::SignalsmithStretch<float> st{12345L};
    uint32_t ch = 0, rate = 0, max_block = 0;
    std::vector<std::vector<float>> in, out;           // per channel scratch, max_block frames
    std::vector<float*> in_ptr, out_ptr;
    void ensure(uint32_t frames_in, uint32_t frames_out) {
        const uint32_t need = std::max(frames_in, frames_out);
        if (need > max_block) {                           // a block above the promised maximum: grow (this allocates)
            max_block = need;
            for (uint32_t c = 0; c < ch; ++c) { in[c].resize(max_block); out[c].resize(max_block); in_ptr[c] = in[c].data(); out_ptr[c] = out[c].data(); }
        }
    }
};

extern "C" {

NUE_API nue_result NUE_CALL nue_stretch_create(uint32_t channels, uint32_t rate, uint32_t flags, uint32_t max_block, nue_stretch* out) {
    if (!out || channels == 0 || channels > 16 || rate < 8000 || rate > 384000) return NUE_ERR_INVALID_ARGUMENT;
    auto* s = new (std::nothrow) nue_stretch_s();
    if (!s) return NUE_ERR_OUT_OF_MEMORY;
    s->ch = channels; s->rate = rate; s->max_block = max_block ? max_block : 4096;
    if (flags & NUE_STRETCH_CHEAPER) s->st.presetCheaper(int(channels), float(rate), false);
    else s->st.presetDefault(int(channels), float(rate), false);
    s->in.assign(channels, std::vector<float>(s->max_block));
    s->out.assign(channels, std::vector<float>(s->max_block));
    s->in_ptr.resize(channels); s->out_ptr.resize(channels);
    for (uint32_t c = 0; c < channels; ++c) { s->in_ptr[c] = s->in[c].data(); s->out_ptr[c] = s->out[c].data(); }
    *out = s;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_stretch_destroy(nue_stretch s) { delete s; }
NUE_API void NUE_CALL nue_stretch_reset(nue_stretch s) { if (s) s->st.reset(); }

NUE_API nue_result NUE_CALL nue_stretch_set_pitch_semitones(nue_stretch s, float st) {
    if (!s || !(st >= -48.0f && st <= 48.0f)) return NUE_ERR_INVALID_ARGUMENT;
    s->st.setTransposeSemitones(st);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_stretch_set_pitch_factor(nue_stretch s, float f) {
    if (!s || !(f >= 0.05f && f <= 20.0f)) return NUE_ERR_INVALID_ARGUMENT;
    s->st.setTransposeFactor(f);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_stretch_set_formant_factor(nue_stretch s, float f, nue_bool comp) {
    if (!s || !(f >= 0.25f && f <= 4.0f)) return NUE_ERR_INVALID_ARGUMENT;
    s->st.setFormantFactor(f, comp != 0);
    return NUE_OK;
}

NUE_API uint32_t NUE_CALL nue_stretch_input_latency(nue_stretch s) { return s ? uint32_t(s->st.inputLatency()) : 0; }
NUE_API uint32_t NUE_CALL nue_stretch_output_latency(nue_stretch s) { return s ? uint32_t(s->st.outputLatency()) : 0; }

NUE_API nue_result NUE_CALL nue_stretch_process(nue_stretch s, const float* in, uint32_t in_frames, float* out, uint32_t out_frames) {
    if (!s || (!in && in_frames) || (!out && out_frames)) return NUE_ERR_INVALID_ARGUMENT;
    if (!in_frames && !out_frames) return NUE_OK;
    s->ensure(in_frames, out_frames);
    const uint32_t ch = s->ch;
    for (uint32_t c = 0; c < ch; ++c)
        for (uint32_t i = 0; i < in_frames; ++i) s->in[c][i] = in[size_t(i) * ch + c];
    s->st.process(s->in_ptr.data(), int(in_frames), s->out_ptr.data(), int(out_frames));
    for (uint32_t c = 0; c < ch; ++c)
        for (uint32_t i = 0; i < out_frames; ++i) out[size_t(i) * ch + c] = s->out[c][i];
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_stretch_flush(nue_stretch s, float* out, uint32_t out_frames) {
    if (!s || (!out && out_frames)) return NUE_ERR_INVALID_ARGUMENT;
    if (!out_frames) return NUE_OK;
    s->ensure(0, out_frames);
    s->st.flush(s->out_ptr.data(), int(out_frames));
    const uint32_t ch = s->ch;
    for (uint32_t c = 0; c < ch; ++c)
        for (uint32_t i = 0; i < out_frames; ++i) out[size_t(i) * ch + c] = s->out[c][i];
    return NUE_OK;
}

NUE_API uint32_t NUE_CALL nue_stretch_buffer(const float* in, uint32_t in_frames, uint32_t channels, uint32_t rate, float speed, float semitones, float* out, uint32_t capacity) {
    if (!in || !out || !in_frames || !(speed > 0.05f && speed < 20.0f)) return 0;
    nue_stretch s = nullptr;
    const uint32_t out_frames = std::min<uint32_t>(capacity, uint32_t(std::floor(double(in_frames) / double(speed) + 0.5)));
    if (!out_frames || NUE_FAILED(nue_stretch_create(channels, rate, 0, std::max(in_frames, out_frames), &s))) return 0;
    nue_stretch_set_pitch_semitones(s, semitones);
    // The filter delays the signal by input + output latency: feed the sound followed by silence, drop the leading latency from the result.
    const uint32_t lat_in = nue_stretch_input_latency(s), lat_out = nue_stretch_output_latency(s);
    const double rate_ratio = double(in_frames) / double(out_frames);
    const uint32_t lead = lat_out + uint32_t(std::ceil(double(lat_in) / rate_ratio));
    const uint32_t total_out = out_frames + lead;
    const uint32_t total_in = uint32_t(std::ceil(double(total_out) * rate_ratio));
    std::vector<float> padded(size_t(total_in) * channels, 0.0f), result(size_t(total_out) * channels);
    std::copy(in, in + size_t(in_frames) * channels, padded.begin());
    const nue_result r = nue_stretch_process(s, padded.data(), total_in, result.data(), total_out);
    uint32_t written = 0;
    if (!NUE_FAILED(r)) {
        std::copy(result.begin() + size_t(lead) * channels, result.end(), out);
        written = out_frames;
    }
    nue_stretch_destroy(s);
    return written;
}

}  // extern "C"
