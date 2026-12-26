# NUE audio module

Library `nue::audio` (`src/audio`, static, on top of `nue::nue`). It adds codecs, signal processing and spatial rendering **on top of** the native audio API
and the mixer; it changes neither `audio.h` nor `mixer.h`. Headers (not included by `nue/nue.h`):

| Header | What |
|---|---|
| `nue/audio_codec.h` | game ADPCM block decoders, streaming decoder `nue_adec` (WAV, FLAC, Ogg Vorbis, Ogg Opus, Xbox 360 XMA, ASF with WMA 1 / 2, raw PSX / DSP / XAS / EA-XA / IMA / MS / Xbox / XMA), XMA frame decoder, prefetch stream |
| `nue/audio_dsp.h` | resampler, channel mixer, HQ converter, compressor, limiter, dynamic range modes, EBU R128 loudness, FDN reverb with EFX / EAX / I3DL2 model, convolver |
| `nue/audio_spatial.h` | scene maths, panning, binaural, ambisonics, HRTF (SOFA files), platform / object-audio backend hook |
| `nue/audio_perf.h` | performance mode: calibration, tier choice by CPU and memory, automatic governor |
| `nue/audio_fx.h` | time stretch / pitch, engine sound (synth and rev-sweep player), haptics from audio, latency tracker |

Research and licences: [NUE_RESEARCH_AUDIO.md](NUE_RESEARCH_AUDIO.md), [THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md). Requests to other areas: [REQUESTS_audio.md](REQUESTS_audio.md).

## How it plugs into the mixer

```
 file / memory / pack entry -> nue_adec  --pull--> NUE_VOICE_CALLBACK voice   (nue_adec_pull_s16 / _f32 are nue_voice_desc.pull)
                                         \-decode_all-> nue_buffer (static voice)
 bus -> NUE_EFFECT_CALLBACK slot: callback = nue_reverb_dsp / nue_compressor_dsp / nue_limiter_dsp / nue_drc_dsp / nue_convolver_dsp, userdata = handle
 master chain: nue_drc (compressor + look-ahead limiter), nue_loudness meter on the mixer output
 3D: nue_spatial_evaluate on the mixer's own 3D parameters, or nue_spatial_render_source for sources the application routes itself
```

Reverb and convolver effects return the **wet signal only**; set the effect's `wet_dry` or use a send bus. Everything is tested on the mixer in manual mode
(`tests/audio/test_dsp.cpp`: reverb as bus effect, bit-identical twice; `test_codec.cpp`: a decoder driving a callback voice).

## Codecs (`audio_codec.h`)

| Format | Block / frame API | Streaming (`nue_adec`) | Tested against |
|---|---|---|---|
| PCM u8 / s8 / s16 le/be / s24 / s32 / f32 | - | WAV and raw | exact values |
| IMA ADPCM (WAV 0x11) | `nue_adpcm_ima_wav_decode_block` | WAV, raw | hand-computed steps + hash of a Python transcription of the reference decoder (mono, stereo, 4 ch) |
| Microsoft ADPCM (0x02) | `nue_adpcm_ms_decode_block` | WAV (coefficients from the header), raw | hand-computed block + hash |
| Xbox ADPCM (0x69) | `nue_adpcm_xbox_decode_block` | WAV, raw | hash (mono, stereo) |
| PlayStation SPU / VAG | `nue_adpcm_psx_decode_frame` | raw, interleave, checkpoints for seek | hash incl. bad filter / shift / flag 7 frames |
| GameCube / Wii DSP ADPCM | `nue_adpcm_dsp_decode_frame` (+ nibble helpers) | raw with per-channel coefficients | hash |
| EA XAS v1 | `nue_adpcm_ea_xas_decode_block` | raw | hash (stereo) |
| EA XAS v0 (Ginsu sweeps, 0x13-byte frames) | `nue_adpcm_ea_xas_v0_decode_frame` | raw (`NUE_ACODEC_EA_XAS_V0`, mono) | hash |
| EA-XA v1 / v2, stereo v1, 0xEE PCM frames | `nue_adpcm_ea_xa_decode_frame`, `_frame_ex`, `_stereo_frame` | raw (mono, ADPCM and 0xEE frames mixed, seekable) | hash |
| FLAC | - | yes | **bit exact** against embedded PCM, seek exact |
| Ogg Vorbis | - | yes (whole compressed file is read into memory) | tone frequency / level per channel, 5.1 channel order, seek |
| Ogg Opus | - | yes (own Ogg reader, 200 ms pre-roll on seek) | tone level, length, seek error < 0.005, tags with loop points |
| MP3 (minimp3) | - | yes (the file is held in memory, sample exact seek, gapless with a Xing / LAME tag) | tone level, exact length, seek exact |
| XMA1 / XMA2 (Xbox 360) | `nue_xma_decode_frame_f32` / `_s16`, mono or stereo frames of 512 samples | WAV (0x0165, 0x0166, `XMA2` chunk), raw; several streams for more channels | see below |
| WMA 1 / WMA 2 | - | ASF files (`.wma`), mono or stereo, up to 48 kHz | see below |
| LC3 (liblc3) | `nue_lc3_*`: 7.5 / 10 ms frames, 8-48 kHz, any channel count, packet loss concealment | - | 96 kbps / channel round trip: 73 dB SNR |

Loop points come from WAV `smpl`, Vorbis comments (`LOOPSTART`, `LOOPEND` or `LOOPLENGTH`, FLAC / Vorbis / Opus) or the raw description; `nue_adec_set_loop(dec, n)`
wraps inside the decoder, so a voice never sees the seam. Seeking is sample exact for every codec; ADPCM streams keep a state checkpoint every 256 codec frames.
Memory sources never allocate in `read`; use `nue_adec_stream` (prefetch thread + lock-free ring) for file sources on the audio thread.
That thread fills the ring, sleeps until half of it has been played and fills it again: two wake-ups a second with the default ring of one second, none after the end of the stream.

### XMA

XMA is WMA Pro with a fixed profile. The frame decoder (`src/audio/codecs/xma.cpp`) is our own code; its number tables come from FFmpeg's LGPL tree
([THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md)). Whole files go through `nue_adec` (trimmed to the encoder's sample count, sample exact seek and loops); recompiled games use the
model of the console's XMA unit ([LEGACY_X360.md](LEGACY_X360.md)), which is built on the same frame functions.

* Tests in the repository make their own streams with a small encoder (`tests/audio/xma_writer.hpp`): the signal comes back with more than 55 dB SNR in every subframe layout and
  sample rate, mono, stereo and mid/side. Damaged and random data never crash; a damaged frame is silence and `NUE_ERR_CORRUPT`.
* Checked once by hand against ffmpeg 9.1 on 195 sounds of a commercial game (30 and 48 kHz, mono and stereo, 16 million samples; not in the repository): same length, largest
  difference 0.016 of one 16-bit step. All its XMA sounds (more than 5000) decode without a damaged frame.
* Cost on a laptop x64 CPU: about 2 us per mono and 4 us per stereo frame of 512 samples, 0.02 % and 0.04 % of one core per 48 kHz stream, plus the XMA unit's own work.
  **Not measured on ARM64** (NEON code compiled only).
* Not done: XACT wave banks (`.xwb`) as a container. An entry can be opened with `nue_adec_open_raw_*` when the caller knows its offset, size and format.

### WMA

WMA 1 and 2 (format tags 0x0160 and 0x0161) in ASF files, through `nue_adec` like every other codec: `nue_adec_open_file`, `_source` or `_memory`, then `nue_adec_read_*`,
`nue_adec_seek`, `nue_adec_stream`. The frame decoder (`src/audio/codecs/wma.cpp`) and the ASF reader (`codecs/dec_wma.cpp`) are our own code; the number tables come from FFmpeg's LGPL
tree ([THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md)). The transform and the Huffman reader are shared with XMA (`codecs/wma_common.hpp`),
and so are the tables of the transform (`codecs/wma_transform.cpp`). Tables are made when the first stream that needs them is opened.

* The compressed file is not held in memory. Opening reads the header and a few packets at both ends (about 135 KB of a 10 MB song), because the packets carry times that give the exact
  frame number; a seek reads a few packets around the target. A file without usable times is read once when it is opened. `read` and `seek` do not allocate.
* The length is whole frames (up to 2048 samples), as FFmpeg reports it: the encoder's delay at the start is removed, its padding at the end is not. For a gapless loop set loop points.
* A damaged or missing packet is silence and `NUE_ERR_CORRUPT`, and the song goes on at the right time. So does `nue_adec_stream`, for every codec.
* Low bit rates replace high bands by noise. Its values repeat after a seek unless the file has blocks without any data; the level is always right.
* Rejected (`NUE_ERR_UNSUPPORTED`): WMA Pro, lossless, voice, encrypted files, more than 2 channels, rates above 48 kHz. Tags (title, artist) are not read. xWMA (`RIFF XWMA`) is not done.
* Tests make their own files (`tests/audio/wma_writer.hpp`): every block size, both envelope codings, bit reservoir, mid / side, noise, all payload forms of ASF, damage.
* Checked once by hand against ffmpeg 9.1 (not in the repository). The 115 songs of a commercial game (WMA 2, 44.1 kHz stereo, 160 kbit/s, 8.8 hours): same length, largest difference
  0.024 of one 16-bit step, and 60 random seeks in each give exactly the samples of the straight decode. 84 files made by FFmpeg's encoder (WMA 1 and 2, 8 to 48 kHz, mono and stereo) and 35 made
  by the test writer: largest difference 0.013. Real WMA 1 files, and files from other encoders than FFmpeg's and Microsoft's, have not been tried.
* Cost on a laptop x64 CPU: about 13 us per stereo frame of 2048 samples at 160 kbit/s, 0.03 % of one core per song. **Not measured on ARM64** (NEON code compiled only).

Known gaps: EA container parsing (SCHl, ABK) belongs to nue_assets; EA-XA "PCM frames" (0xEE) belong to that parser; only mono EA-XA is streamed; Opus mapping family 255
(ambisonics) and chained Ogg streams are rejected; no MP3 / AAC / ATRAC (no vendored decoder yet: minimp3 is public domain and the next candidate).

NFSU2 itself does its own decoding in game code and uses DirectSound as a single streaming ring buffer, so these decoders serve the console layers and the asset tools first.

## DSP (`audio_dsp.h`)

* **Resampler** (`nue_resampler_*`, `nue_resample_buffer`): Kaiser windowed sinc, 4 qualities (36 / 68 / 128 / 260 taps, 60 / 80 / 100 / 120 dB), streaming, ratio can
  change while running, deterministic regardless of how input is chunked (tested bit for bit). Measured on a 1 kHz tone 48 -> 44.1 kHz: 77 / 96 / 124 / 133 dB
  SNR against 55 dB for `nue_audio_convert`. Latency = half the kernel in input frames.
  Stereo 44.1 -> 48 kHz at medium quality takes about 1.4 ms of a laptop x64 CPU per second of sound (0.14 % of one core); mono, stereo and groups of four channels use SIMD.
* **Channel mixer** (`nue_chanmix_*`, `nue_audio_convert_hq`): layouts by WAVE speaker mask, BS.775-style down mixes (center and surrounds at -3 dB), optional
  normalisation, LFE inclusion, surround fill for up mixes. Format conversion is identical to `nue_audio_convert`; mono -> stereo agrees; the 5.1 -> stereo gains
  differ on purpose (the engine converter halves the sum).
* **Dynamics**: `nue_compressor` (soft knee, linked detector, auto make-up), `nue_limiter` (look-ahead, sliding-minimum gain so the ceiling holds by construction;
  true-peak mode keeps the reconstructed signal within 0.3 dB of the ceiling), `nue_drc` with modes speakers / headphones / TV / night (32 dB input range becomes
  32 / 28 / 31 / 18 / 5 dB for off / speakers / headphones / TV / night in the test).
* **Loudness**: `nue_loudness` meter (momentary, short term, integrated, LRA, sample / true peak; libebur128), `nue_loudness_analyze`, `nue_loudness_normalization_gain`
  with a true-peak ceiling. 1 kHz stereo -20 dBFS peak reads -19.99 LUFS (expected -20.0).
* **Reverb**: `nue_reverb` is an 8 line FDN (Hadamard feedback, per-line RT60 and HF damping, optional modulation and echo) with early reflections, diffusion and
  tone shelves; parameters are the EFX model. Measured RT60 follows `decay_time` within 1 % (0.50 / 1.50 / 2.99 s); `decay_hf_ratio` darkens the tail
  (high-frequency share 2.0 -> 0.007 at ratio 0.3). `nue_reverb_params_from_i3dl2` / `_from_eax` take the DirectSound / EAX units (mB, percent); 30 I3DL2 presets by
  index or name. `nue_convolver` is a uniformly partitioned FFT convolver (latency = block size) with IR resampling; `nue_ir_generate_room` makes a test IR.
  Limits: `decay_hf_ratio > 1` and `decay_lf_ratio` are accepted but not modelled in the loop (HF cannot decay slower than the mids here); the pan vectors use only
  their left/right part; early reflections are a fixed 8 tap pattern, not a room simulation.

**EAX / EFX presets** (`nue_efx_preset*`): 113 environments in the units of `nue_reverb_params` (GENERIC, PADDEDCELL, ROOM, ... CAVE, ARENA, FOREST, UNDERWATER, castle, factory, sports, ...),
the EAX 1.0 / 2.0 environments among them, looked up by index or name. The numbers come from OpenAL Soft's `efx-presets.h` (licence flagged in THIRD_PARTY_AUDIO.md). A DirectSound layer
that receives an EAX environment id picks the preset by name; one that receives EAX property sets converts them with `nue_reverb_params_from_eax`. The test renders every preset
through the reverb and checks the ranges and that the output is finite.

## Spatial (`audio_spatial.h`)

`nue_spatial_evaluate` is the scene maths alone (distance models as in `mixer.h`, cone in dB, occlusion, Doppler `(c + vl) / (c + vs)`), usable by the DirectSound layer on
the mixer's own voices. The renderer has three built-in modes and a backend hook: sine-law stereo and pairwise 2D VBAP for any mask (constant power, tested on stereo,
5.1, 7.1), a spherical-head binaural model (Woodworth interaural delay: 32 samples at 90 degrees, head shadow, rear cue) replaced by a measured HRTF set through
`nue_spatial_set_hrtf`, and ambisonic encode (ACN / SN3D, orders 1-3) with a regularised mode-matching decoder. Elevation is encoded in ambisonics only; PAN and the
head model are horizontal. Gains and delays glide between blocks (no clicks). `nue_spatial_backend_ops` is where Windows Sonic / Dolby Atmos for Headphones, the Android
13 `Spatializer`, Apple PHASE, ADM or IAMF renderers attach: they receive the evaluated sources of the block, and if one fails the built-in renderer takes over for
that block. **No platform spatializer is implemented yet**; each needs a request to its platform session once the API surface is confirmed from official documentation.

## Performance mode (`audio_perf.h`)

A governor that keeps the sound running on a machine that cannot keep up, in the order the user asked for: decide before starting, step down when saturated,
step back up when there is room.

* **Tiers** (`nue_dsp_quality`): FULL, BALANCED, LOW, MINIMAL. Every processor can be switched while it runs: the reverb loses modulation and echo, then runs with 4 lines
  instead of 8 (the decay time stays right: T60 1.49 / 1.50 / 1.50 s), then is off; the convolver uses half, a quarter, none of its partitions; the limiter detects
  sample peaks instead of true peaks; the compressor drops the RMS detector; spatial goes HRTF -> head model -> panning -> panning without tone filters; the resampler
  changes its filter (history kept). `nue_perf_get_plan(tier)` gives the numbers for what the application owns (voice count scale 1 / 0.75 / 0.5 / 0.35, block size,
  resample quality, share of an impulse response worth loading).
* **Before it starts**: `nue_perf_calibrate()` times the real processors on this CPU for about 50 ms (cached), `nue_perf_detect()` reads the free memory and cores from the
  engine, `nue_perf_choose_tier(costs, caps, workload)` estimates CPU (fraction of one core) and memory (`nue_*_memory_bytes`) of the workload at each tier and returns the
  best tier that fits, or MINIMAL with `fits = false` when nothing fits, so the application can warn instead of stuttering. Memory is a real saving, not only CPU:
  `nue_reverb_create_q` allocates only what its level needs (345 KiB at FULL, 211 KiB at LOW at 48 kHz).
* **While it runs**: feed `nue_perf_report` a sample every 10-50 ms (`nue_perf_sample_from_engine` builds it from the mixer / stream stats and the OS memory pressure). A
  load above 80 % for 120 ms (60 ms above 100 %) or any underrun steps one tier down (never twice within 250 ms); OS memory pressure HIGH / CRITICAL forces BALANCED / LOW at
  once and blocks climbing; 5 s below 45 % load climbs one tier, and a step up that does not hold doubles the wait (up to 60 s), so it cannot oscillate. Registered
  processors (`nue_perf_register`) are switched by the governor itself; a callback tells the application (to scale its voices).
* **The user's switch**: `nue_perf_force_tier` pins a tier ("performance mode" on), `nue_perf_set_automatic` hands it back.
* Not covered: the mixer's own voice limit and block size belong to core (the plan tells the numbers; applying them is the application's job), and the decoders (Vorbis / Opus
  decode cost is small next to the processors above).

## Effects and tools (`audio_fx.h`)

* **Time stretch / pitch** (`nue_stretch_*`, signalsmith-stretch): speed and pitch independent, streaming with a fixed seed (deterministic). Measured: 2x slower keeps 440 Hz
  (440 +-2), +12 semitones at the same speed gives 880 Hz, a silent channel stays silent. `NUE_STRETCH_CHEAPER` halves the window for weak devices.
* **Engine sound**: `nue_engine_synth` (additive firing harmonics of rpm / 60 * cylinders / 2, load makes it brighter, lumpy idle, intake hiss, turbo whine, rev limiter chop)
  and `nue_engine_sweep` (the Ginsu method: scrub a recorded rev sweep by RPM, loop the grain around the position of that RPM, re-pitch by rpm / rpm of the grain,
  cross-fade 20 ms). The sweep player hits the wanted frequency within 0.1 % on a synthetic sweep.
* **Haptics** (`nue_haptics_*`): two motor strengths from the audio (bass below 150 Hz -> heavy motor, above 800 Hz -> light motor), fast attack, slow release.
* **Latency tracker** (`nue_latency_tracker_*`): median of the last samples of `nue_audio_stream_get_latency`, a new route (two samples beyond the jump) restarts the
  average, classification wired / wireless low / wireless / high and the video delay that matches the sound.

## Tests

`ctest --preset <name>` runs `nue_audio_test_codec`, `_formats`, `_dsp`, `_spatial`, `_perf`, `_fx`, `_xma`, `_wma`: null backend only, no device, deterministic. Fixtures: `tests/audio/gen_adpcm_vectors.py`
(independent reference decoders, run with plain Python) and `gen_fixtures.py` (needs `pip install soundfile numpy`; Vorbis / Opus / FLAC files made with libsndfile).

## Status

| Item | State |
|---|---|
| 1 codecs and streaming (ADPCM families, WAV, FLAC, Vorbis, Opus, MP3, LC3, XMA, WMA) | implemented and tested |
| 2 resampler / converter | implemented and tested |
| 3 dynamics, loudness, DRC modes | implemented and tested |
| 4 reverb (FDN, convolution), EFX / I3DL2 / EAX model, 113 EFX / EAX presets | implemented and tested |
| 5 spatial: pan, binaural model, ambisonics, SOFA HRTF, hooks | implemented and tested (SOFA tested on the MIT KEMAR file kept in `tests/audio/data` as an experiment with an unconfirmed licence, and locally on CIPIC; the library ships no HRTF data); platform spatializer backends not written |
| performance mode (tiers, calibration, tier choice by CPU / memory, governor) | implemented and tested |
| 7 tier 3: time stretch, LC3, engine sound, haptics, latency tracker | implemented and tested |
| 6 ADM, IAMF | not started (candidates in the research document) |
| tier 3: voice chat helpers (RNNoise, WebRTC audio processing) | not started: the Opus encoder is compiled in, nothing is wrapped |
| `tools/nue_audio` | `info`, `decode`, `loudness`, `raw`; no DSP commands yet |

**Pending for 32 bits:** `tests/abi/reference/ptr32.txt` is not updated for the audio group (it only knows audio API 2 or older). The project builds 64 bits only since 2026-12-13, so nobody generates it; when 32 bits comes back, run `NUE_ABI_UPDATE=1 ctest -R nue_test_abi` on the x86 preset (audio is at API version 8). Until then `nue_test_abi` fails on an x86 build.
