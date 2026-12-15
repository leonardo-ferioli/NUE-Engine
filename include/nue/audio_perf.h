/*
 * NUE engine - audio performance mode (module `nue_audio`, library nue::audio, header not included by nue.h).
 *
 * A governor that keeps the audio running when the machine cannot keep up:
 *
 *   before it starts   nue_perf_calibrate() times the real processors on this CPU, nue_perf_choose_tier() compares the estimated CPU and memory of a
 *                      workload (voices, reverbs, convolvers, spatial sources) with what the machine has and picks the best tier that fits; `fits` is false
 *                      when even the lowest tier does not, so the application can warn or refuse instead of stuttering.
 *   while it runs      nue_perf_report() is fed the mixer / stream load and underruns and the OS memory pressure; it steps down a tier quickly when the audio
 *                      saturates and steps back up slowly (with back-off, no oscillation) when there is room again. Every registered processor is switched
 *                      by itself, and the application is told through a callback (to scale the number of voices, for instance).
 *
 * Tiers are the nue_dsp_quality levels of audio_dsp.h (FULL, BALANCED, LOW, MINIMAL). The governor is deterministic: it only looks at the numbers it is given
 * (the calibration is the one place that reads a clock), so the same reports produce the same tier changes.
 *
 * Threading: nue_perf_report / nue_perf_set_mode may be called from the audio thread (they never allocate; registration uses a try-lock and a report that
 * collides with a registration is simply skipped). register / unregister / create / destroy from any other thread.
 */
#ifndef NUE_AUDIO_PERF_H
#define NUE_AUDIO_PERF_H

#include "nue/base.h"

#ifndef NUE_AUDIO_API_VERSION
#define NUE_AUDIO_API_VERSION 6u
#endif

#include "nue/audio_dsp.h"
#include "nue/audio_spatial.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef nue_dsp_quality nue_perf_tier;          /* NUE_QUALITY_FULL .. NUE_QUALITY_MINIMAL */

/* What a tier means for the parts the governor does not own: the application applies these (nue_mixer max_voices, block size, ...). */
typedef struct nue_perf_plan {
    uint32_t struct_size;
    nue_perf_tier tier;
    nue_resample_quality resample_quality;      /* for voice rate conversion: HIGH, MEDIUM, FAST, FAST */
    float voice_scale;                          /* 1, 0.75, 0.5, 0.35: multiply the number of simultaneous voices by it */
    uint32_t block_frames_hint;                 /* mixing block: 256, 256, 512, 1024 (bigger blocks cost less per sample and add latency) */
    nue_bool reverb_on, convolver_on, true_peak_on, hrtf_on;
    nue_spatial_mode max_spatial_mode;          /* the richest spatial mode worth using at this tier */
    float ir_fraction;                          /* share of a convolver's impulse response worth loading: 1, 0.5, 0.25, 0 (the memory follows) */
} nue_perf_plan;
NUE_API nue_result NUE_CALL nue_perf_get_plan(nue_perf_tier tier, nue_perf_plan* out);
NUE_API const char* NUE_CALL nue_perf_tier_name(nue_perf_tier tier);

/* ---------------------------------------------------------------------------- before it starts */

/* Measured cost of the processors on this machine, as CPU seconds per second of audio (1.0 = one whole core) for ONE instance of stereo 48 kHz audio. */
typedef struct nue_perf_costs {
    uint32_t struct_size;
    double resample_voice[4];                   /* one resampled stereo voice, by nue_resample_quality FAST..BEST (index = quality) */
    double reverb_full, reverb_low;             /* one stereo reverb at FULL / BALANCED and at LOW (MINIMAL costs nothing) */
    double convolver_partition;                 /* per 512-frame partition of a stereo convolver */
    double spatial_pan, spatial_binaural;       /* one source */
    double dynamics;                            /* compressor + limiter pair */
    double measured_ms;                         /* how long the calibration took */
} nue_perf_costs;

/* Times the real processors for a few milliseconds (once; cached for the process). Safe to call from any thread, never from the audio thread. */
NUE_API nue_result NUE_CALL nue_perf_calibrate(nue_perf_costs* out);
/* A conservative table for when calibrating is not possible (tests, tools). */
NUE_API void NUE_CALL nue_perf_costs_default(nue_perf_costs* out);

typedef struct nue_perf_caps {
    uint32_t struct_size;
    uint64_t memory_available;                  /* bytes the audio may count on (0 = unknown: no memory limit applied) */
    uint32_t cpu_logical_cores;                 /* 0 = unknown */
    float cpu_headroom;                         /* fraction of ONE core the audio thread may use, default 0.6 when 0 */
    float memory_fraction;                      /* fraction of memory_available the audio may use, default 0.2 when 0 */
} nue_perf_caps;
/* Fills caps from nue_memory_get_info / nue_system_get_info (needs the engine initialised; fields stay 0 / unknown otherwise). */
NUE_API nue_result NUE_CALL nue_perf_detect(nue_perf_caps* out);

typedef struct nue_perf_workload {
    uint32_t struct_size;
    uint32_t channels, sample_rate;             /* output layout (1..8) and rate */
    uint32_t voices;                            /* voices that need rate conversion at the same time */
    uint32_t reverbs;                           /* stereo-or-wider reverb instances */
    uint32_t convolvers, convolver_ir_frames, convolver_ir_channels;
    uint32_t spatial_sources;                   /* sources rendered by nue_spatial */
    nue_spatial_mode spatial_mode;              /* the mode the application would like */
    uint32_t dynamics_chains;                   /* compressor + limiter pairs */
    uint64_t extra_memory_bytes;                /* decoders, sample banks, anything else the audio holds */
} nue_perf_workload;

typedef struct nue_perf_estimate {
    uint32_t struct_size;
    nue_perf_tier tier;
    double cpu_fraction;                        /* of one core, at this tier */
    uint64_t memory_bytes;
    nue_bool fits;                              /* within caps */
} nue_perf_estimate;
NUE_API nue_result NUE_CALL nue_perf_estimate_tier(const nue_perf_costs* costs, const nue_perf_caps* caps, const nue_perf_workload* work, nue_perf_tier tier, nue_perf_estimate* out);
/* The best tier whose estimate fits; if none does, MINIMAL with out->fits = false. */
NUE_API nue_result NUE_CALL nue_perf_choose_tier(const nue_perf_costs* costs, const nue_perf_caps* caps, const nue_perf_workload* work, nue_perf_estimate* out);

/* ---------------------------------------------------------------------------- while it runs */

typedef enum nue_perf_reason {
    NUE_PERF_REASON_START = 0, NUE_PERF_REASON_LOAD, NUE_PERF_REASON_UNDERRUN, NUE_PERF_REASON_MEMORY, NUE_PERF_REASON_RECOVERED, NUE_PERF_REASON_MANUAL
} nue_perf_reason;

typedef void (NUE_CALL *nue_perf_change_fn)(void* userdata, nue_perf_tier old_tier, nue_perf_tier new_tier, nue_perf_reason reason);

typedef struct nue_perf_desc {
    uint32_t struct_size;
    nue_perf_tier start_tier;                   /* usually the result of nue_perf_choose_tier */
    nue_perf_tier best_tier;                    /* never better than this (default FULL) */
    nue_perf_tier worst_tier;                   /* never worse than this (default MINIMAL) */
    float degrade_load;                         /* mixer load that counts as saturated, default 0.80 */
    float recover_load;                         /* load under which there is room to go up, default 0.45 */
    uint32_t degrade_after_ms;                  /* saturation that has to last, default 120 (200 percent of the budget: immediately) */
    uint32_t recover_after_ms;                  /* calm that has to last before stepping up, default 5000; doubles after each failed recovery up to 60 s */
    nue_perf_change_fn on_change;
    void* userdata;
} nue_perf_desc;

NUE_DEFINE_HANDLE(nue_perf);
NUE_API void NUE_CALL nue_perf_desc_default(nue_perf_desc* desc);
NUE_API nue_result NUE_CALL nue_perf_create(const nue_perf_desc* desc, nue_perf* out);
NUE_API void NUE_CALL nue_perf_destroy(nue_perf g);

typedef enum nue_perf_target_kind {
    NUE_PERF_RESAMPLER = 1, NUE_PERF_REVERB, NUE_PERF_CONVOLVER, NUE_PERF_COMPRESSOR, NUE_PERF_LIMITER, NUE_PERF_DRC, NUE_PERF_SPATIAL
} nue_perf_target_kind;
/* Up to 64 processors; the governor applies the current tier at once and at every change. A resampler follows nue_perf_plan.resample_quality. */
NUE_API nue_result NUE_CALL nue_perf_register(nue_perf g, nue_perf_target_kind kind, void* handle);
NUE_API nue_result NUE_CALL nue_perf_unregister(nue_perf g, void* handle);

typedef struct nue_perf_sample {
    uint32_t struct_size;
    uint32_t dt_ms;                             /* time since the previous report */
    float cpu_load;                             /* nue_mixer_stats.cpu_load or nue_audio_stream_stats.cpu_load (the larger), 0..1+ */
    uint32_t underruns;                         /* underruns since the previous report */
    uint32_t memory_pressure;                   /* nue_memory_pressure: 0 none, 1 moderate, 2 high, 3 critical */
} nue_perf_sample;

/* Feeds one measurement and returns the tier now in force. */
NUE_API nue_perf_tier NUE_CALL nue_perf_report(nue_perf g, const nue_perf_sample* sample);
/* Builds a sample from the engine's own counters (mixer stats, stream stats, memory info) and the delta of underruns since the last call on this governor. */
NUE_API nue_result NUE_CALL nue_perf_sample_from_engine(nue_perf g, nue_mixer mixer, nue_audio_stream stream, uint32_t dt_ms, nue_perf_sample* out);

/* The user's "performance mode" switch: a fixed tier (the automatic logic is paused) or back to automatic. */
NUE_API nue_result NUE_CALL nue_perf_force_tier(nue_perf g, nue_perf_tier tier);
NUE_API nue_result NUE_CALL nue_perf_set_automatic(nue_perf g);
NUE_API nue_perf_tier NUE_CALL nue_perf_get_tier(nue_perf g);
NUE_API nue_bool NUE_CALL nue_perf_is_automatic(nue_perf g);
NUE_API uint32_t NUE_CALL nue_perf_change_count(nue_perf g);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* NUE_AUDIO_PERF_H */
