/*
 * NUE engine - audio effects and tools for games (module `nue_audio`, library nue::audio, header not included by nue.h).
 *
 *   time stretch / pitch shift   independent speed and pitch of any sound (signalsmith-stretch, MIT)
 *   engine sound                 a synthesised car engine (additive firing harmonics + intake noise + turbo) and a sweep player that scrubs a recorded
 *                                rev sweep by RPM (the "Ginsu" style: loop the grain around the position of the current RPM, re-pitch it, cross-fade)
 *   haptics                      turns the audio into the two motor strengths of a game pad (low rumble, high buzz)
 *   latency tracker              smooths the output latency the OS reports (Bluetooth routes jump and wander) and tells how long to delay the video
 *
 * Everything works on interleaved float32 frames. Threading as in audio_dsp.h: parameter setters are real-time safe; render / process never allocate
 * (except nue_stretch_process for blocks larger than the max_block it was created with, which is documented there).
 */
#ifndef NUE_AUDIO_FX_H
#define NUE_AUDIO_FX_H

#ifndef NUE_AUDIO_API_VERSION
#define NUE_AUDIO_API_VERSION 9u
#endif

#include "nue/base.h"
#include "nue/audio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================================================ time stretch / pitch */

NUE_DEFINE_HANDLE(nue_stretch);
enum { NUE_STRETCH_CHEAPER = 1u << 0 };           /* a shorter analysis window: less CPU and latency, a little less quality (use on weak devices) */

/* max_block_frames: the largest in_frames / out_frames the process call will be given (0 = 4096); larger blocks are processed in pieces and allocate. */
NUE_API nue_result NUE_CALL nue_stretch_create(uint32_t channels, uint32_t sample_rate, uint32_t flags, uint32_t max_block_frames, nue_stretch* out);
NUE_API void NUE_CALL nue_stretch_destroy(nue_stretch s);
NUE_API void NUE_CALL nue_stretch_reset(nue_stretch s);
NUE_API nue_result NUE_CALL nue_stretch_set_pitch_semitones(nue_stretch s, float semitones);          /* -48 .. +48, 0 = unchanged */
NUE_API nue_result NUE_CALL nue_stretch_set_pitch_factor(nue_stretch s, float factor);                 /* frequency multiplier, 0.05 .. 20 */
NUE_API nue_result NUE_CALL nue_stretch_set_formant_factor(nue_stretch s, float factor, nue_bool compensate_pitch);   /* keeps voices natural when shifting pitch */
NUE_API uint32_t NUE_CALL nue_stretch_input_latency(nue_stretch s);                                   /* frames of input before the first output means anything */
NUE_API uint32_t NUE_CALL nue_stretch_output_latency(nue_stretch s);
/* Consumes in_frames and produces exactly out_frames: speed = in_frames / out_frames (2 frames in per frame out = twice as fast). Pitch is independent. */
NUE_API nue_result NUE_CALL nue_stretch_process(nue_stretch s, const float* in, uint32_t in_frames, float* out, uint32_t out_frames);
NUE_API nue_result NUE_CALL nue_stretch_flush(nue_stretch s, float* out, uint32_t out_frames);        /* end of a stream: the tail still inside the filter */
/* One shot: plays `in` at `speed` (1 = unchanged) shifted by `semitones`; writes round(in_frames / speed) frames (<= capacity). Returns frames written, 0 on error. */
NUE_API uint32_t NUE_CALL nue_stretch_buffer(const float* in, uint32_t in_frames, uint32_t channels, uint32_t sample_rate, float speed, float semitones, float* out, uint32_t capacity);

/* ============================================================================================================ engine sound */

NUE_DEFINE_HANDLE(nue_engine_synth);

typedef struct nue_engine_synth_desc {
    uint32_t struct_size;
    uint32_t sample_rate;
    uint32_t cylinders;                 /* 1..12, default 4 (four stroke: one firing per cylinder every two revolutions) */
    float idle_rpm, redline_rpm;        /* defaults 850 and 7000 */
    float roughness;                    /* 0..1 cycle to cycle irregularity of the firing, default 0.25 (idle lumpiness) */
    float brightness;                   /* 0..1 how much high harmonic content the exhaust has, default 0.5 */
    float intake_noise;                 /* 0..1 hiss that grows with load and revs, default 0.3 */
    float turbo;                        /* 0..1 whine level at full boost, 0 = naturally aspirated, default 0 */
    uint32_t seed;
} nue_engine_synth_desc;

typedef struct nue_engine_state {
    uint32_t struct_size;
    float rpm;
    float throttle;                     /* 0 (coast, engine braking) .. 1 (full load) */
    float boost;                        /* 0..1 turbo spool (only with turbo > 0) */
    nue_bool limiter;                   /* rev limiter cut: the fuel cut makes a staccato burble */
} nue_engine_state;

NUE_API void NUE_CALL nue_engine_synth_desc_default(nue_engine_synth_desc* d);
NUE_API nue_result NUE_CALL nue_engine_synth_create(const nue_engine_synth_desc* desc, nue_engine_synth* out);
NUE_API void NUE_CALL nue_engine_synth_destroy(nue_engine_synth e);
NUE_API nue_result NUE_CALL nue_engine_synth_set_state(nue_engine_synth e, const nue_engine_state* state);       /* real-time safe, glides */
NUE_API void NUE_CALL nue_engine_synth_render(nue_engine_synth e, float* out_mono, uint32_t frames);             /* overwrites out */
NUE_API float NUE_CALL nue_engine_synth_firing_hz(nue_engine_synth e);                                           /* the fundamental right now */

NUE_DEFINE_HANDLE(nue_engine_sweep);

/* A recorded sweep of the engine from rpm_min to rpm_max (mono). rpm_pos[i] is the sample position that was recorded at rpm_min + i * (rpm_max - rpm_min) / (rpm_count - 1)
 * (ascending or descending); grain[] are ascending sample positions where the sound can be looped without a click (cycle aligned). The data is copied. */
typedef struct nue_engine_sweep_desc {
    uint32_t struct_size;
    const float* pcm;
    uint32_t frames, sample_rate;
    float rpm_min, rpm_max;
    const uint32_t* rpm_pos; uint32_t rpm_count;
    const uint32_t* grain; uint32_t grain_count;
    uint32_t output_rate;               /* 0 = sample_rate */
} nue_engine_sweep_desc;
NUE_API nue_result NUE_CALL nue_engine_sweep_create(const nue_engine_sweep_desc* desc, nue_engine_sweep* out);
NUE_API void NUE_CALL nue_engine_sweep_destroy(nue_engine_sweep e);
/* Renders mono audio for the current rpm: loops the grain window that contains the recorded position of that rpm and re-pitches it by rpm / rpm_of_grain;
 * switching grain (or a jump in rpm) cross-fades over 20 ms. */
NUE_API void NUE_CALL nue_engine_sweep_render(nue_engine_sweep e, float rpm, float* out_mono, uint32_t frames);

/* ============================================================================================================ haptics from audio */

NUE_DEFINE_HANDLE(nue_haptics);

typedef struct nue_haptics_out {
    uint32_t struct_size;
    float low_motor;                    /* 0..1: the heavy rumble (bass energy: engine, explosions, impacts) */
    float high_motor;                   /* 0..1: the light buzz (mid / high transients: gravel, tyre scrub, clicks) */
    float peak;                         /* 0..1 sample peak of the block */
} nue_haptics_out;

NUE_API nue_result NUE_CALL nue_haptics_create(uint32_t sample_rate, nue_haptics* out);
NUE_API void NUE_CALL nue_haptics_destroy(nue_haptics h);
NUE_API void NUE_CALL nue_haptics_reset(nue_haptics h);
NUE_API nue_result NUE_CALL nue_haptics_set_gain(nue_haptics h, float low_gain, float high_gain);                 /* default 1, 1 */
/* Analyses one block of interleaved audio (any channel count; they are summed) and returns the motor strengths at its end: smoothed envelopes with a fast
 * attack and a slower release, so the motors follow the sound without chattering. Call it every 5-20 ms. */
NUE_API nue_result NUE_CALL nue_haptics_process(nue_haptics h, const float* interleaved, uint32_t frames, uint32_t channels, nue_haptics_out* out);

/* ============================================================================================================ latency tracker */

NUE_DEFINE_HANDLE(nue_latency_tracker);

typedef enum nue_latency_class {
    NUE_LATENCY_WIRED = 0,              /* < 50 ms: built-in, USB, wired, low-latency wireless */
    NUE_LATENCY_WIRELESS_LOW,           /* 50..120 ms: aptX LL / LC3 / good Bluetooth */
    NUE_LATENCY_WIRELESS,               /* 120..250 ms: AAC / SBC typical */
    NUE_LATENCY_WIRELESS_HIGH           /* > 250 ms: video should be delayed, or audio-only content */
} nue_latency_class;

typedef struct nue_latency_info {
    uint32_t struct_size;
    float smoothed_ms;                  /* the latency to compensate */
    float jitter_ms;                    /* spread of the recent samples */
    nue_latency_class cls;
    nue_bool route_changed;             /* the level jumped (headphones connected, Bluetooth codec renegotiated): set once, cleared by the next read */
    float video_delay_ms;               /* how long to delay the picture so that it matches the sound (0 when the latency is below the threshold) */
    uint32_t samples;
} nue_latency_info;

/* window: samples averaged (default 16), jump_ms: a change larger than this is a new route and resets the average (default 25). */
NUE_API nue_result NUE_CALL nue_latency_tracker_create(uint32_t window, float jump_ms, nue_latency_tracker* out);
NUE_API void NUE_CALL nue_latency_tracker_destroy(nue_latency_tracker t);
NUE_API void NUE_CALL nue_latency_tracker_add(nue_latency_tracker t, float latency_ms);
NUE_API nue_result NUE_CALL nue_latency_tracker_add_stream(nue_latency_tracker t, nue_audio_stream stream);        /* reads nue_audio_stream_get_latency */
NUE_API nue_result NUE_CALL nue_latency_tracker_get(nue_latency_tracker t, nue_latency_info* out);
NUE_API nue_latency_class NUE_CALL nue_latency_classify(float latency_ms);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* NUE_AUDIO_FX_H */
