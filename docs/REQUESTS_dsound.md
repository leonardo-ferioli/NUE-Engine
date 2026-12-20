# Requests from the legacy_dsound session

The layer is described in [LEGACY_DSOUND.md](LEGACY_DSOUND.md). Branch of this session: `legacy-dsound` (it contains a merge of `audio` at `c0e2702`).

## To core (root files)

1. **Merge order.** `legacy-dsound` needs `src/audio` (`nue::audio`) from branch `audio`; the merge commit is already in this branch, so merging `audio` into
   `main` first (or together) is enough. No file of `audio` was changed here. The only conflict of that merge was the generated ABI reference version lines
   (`tests/abi/reference/*.txt`); it was resolved to `assets 2 / audio 1 / core 4099`. Please re-run `NUE_ABI_UPDATE=1 ctest -R nue_test_abi` on the merge
   result if `main` moved.
2. **Root `CMakeLists.txt`, two additions (done, minimal):** `option(NUE_WITH_LEGACY_DSOUND ... OFF)` next to the D3D9 option, and
   `if(NUE_WITH_LEGACY_DSOUND) add_subdirectory(src/legacy/dsound) endif()` after the D3D9 block. Nothing else outside this session's folders was touched.
3. **CI.** Add `-DNUE_WITH_LEGACY_DSOUND=ON` to the Windows x86, Windows x64 and Linux x64 jobs (the Level A library and its tests are portable; the COM
   facade, `dsound.dll` and their tests are Windows only and skipped elsewhere by the CMake file). The ctest names are `nue_dsound_device`, `nue_dsound_nue`
   (everywhere), `nue_dsound_com`, `nue_dsound_dll_test` (Windows). The differential test `nue_dsound_differential` is built on Windows but **not** in ctest
   (it runs in real time for about 3 s and needs an audio endpoint; `-DNUE_DSOUND_SYSTEM_TESTS=ON` registers it).
4. **Install/export.** `nue_legacy_dsound` is a static library with the alias `nue::legacy_dsound`; it is not in `nueTargets`. If the SDK package should carry
   it (component `legacy_dsound` as `docs/ABI.md` 3 says), add it to the export set; the headers `include/nue_legacy/dsound_*.hpp` are already covered by the
   `install(DIRECTORY include/nue_legacy ...)` rule. `dsound.dll` is a deployment artifact (copy next to a game), not an SDK file.
5. **Docs.** `docs/ROADMAP.md` lists `legacy_dsound` as "Planned": it can move to "In development". Add `LEGACY_DSOUND.md` and `THIRD_PARTY_DSOUND.md` to the installed
   docs list if wanted.
6. **ABI guard.** Nothing under `include/nue/` changed, so no version bump and no `API_CHANGES.md` line was needed. The new public headers
   (`include/nue_legacy/dsound_*.hpp`) are C++ and are not read by `tools/abi/gen_abi_probe.py`; they are the layer's own API (versioning below).

## To core (mixer: what would let the layer sit on `nue_mixer` voices instead of its own DirectSound mixer)

The layer renders DirectSound voices itself because `mixer.h` cannot express four DirectSound behaviours. None of them blocks anything; they are the list to
close if the layer should ever use `nue_mixer` directly.

| Gap | DirectSound behaviour | What `mixer.h` does |
|---|---|---|
| one-shot ring | `Play` without `DSBPLAY_LOOPING` stops at the end of the buffer, the position goes back to 0, a stop notification fires | a `NUE_VOICE_RING` voice always loops |
| pan law | `SetPan` attenuates only the far channel by `|pan|` mB; a centred sound is at unity in both channels | constant power: -3 dB per channel at the centre (the layer would lower every centred sound by 3 dB) |
| write cursor | at least about 30 ms ahead of the play cursor (measured on Windows 11) | play + pending block + device latency, which can be less |
| notifications | positions in bytes, plus `DSBPN_OFFSETSTOP` at stop | `nue_voice_ring_set_notifications` has no stop notification |

## To the audio session (`nue-audio`)

Sent as a message as well. Nothing is duplicated: the layer calls `nue_resampler`, `nue_chanmix`, `nue_spatial_*` and `nue_reverb_*`. Open items:

* **Resampler inner loop (measured; this is where the DirectSound layer's time goes).** With the layer's own cost down to 3-4 ns per frame, `nue_resampler_process` is about 97 % of
  every resampled buffer: 124 ns per output frame for 44.1 kHz stereo to 48 kHz at MEDIUM (68 taps), about 100 ns per stereo voice in general; 32 resampled stereo buffers take 31 % of a
  core. The loop in `src/audio/dsp/resampler.cpp` runs one channel after another with two scalar sums (`a += r0[j] * x; b += r1[j] * x`), so each channel waits on its own chain of 68
  additions. Two changes, both prototyped outside the tree and measured (68 taps, x64, clang -O2):
  1. **Bit-exact:** advance the chains of all channels together (loop interchange with a fixed channel count: `for j { for c { a[c] += k0 * x[c]; b[c] += k1 * x[c]; } }`, or for stereo
     one SSE2 register `[aL, aR, bL, bR]`). Every channel still adds in the same order, so the output does not change by one bit: 1.0x mono, **2.0x stereo**, **3.5x 5.1**.
  2. **Not bit-exact (last-bit differences, 4.5e-8 measured):** blend the two phase rows first (`k[j] = r0[j] + (r1[j] - r0[j]) * mu`, one multiply per tap instead of two) and keep partial
     sums: **4.9x stereo**. It changes the pinned hashes of both modules, so it is your decision.
  Also seen in that function: `buf.insert` (can allocate) and `buf.erase` of the history every 4096 frames run on the audio thread; a ring of fixed capacity would remove both.
  **State:** change 1 and the reserved history are done by the audio session (branch `audio`, `0ca6fe6`); verified here: identical hashes, 1.7x for the stereo resampler alone, 2.5x to
  2.7x for 5.1 (A/B under load, thread CPU time). Change 2 is not done (it changes pinned hashes; the audio session offers it as an opt-in). New finding: 32 buffers at 22.05 kHz cost about
  370 ns per buffer and frame against about 210 ns for one buffer alone; each `nue_resampler` builds its own coefficient table (about 70 KB at MEDIUM, 2.2 MB for 32 buffers), which
  does not fit the L2 cache. Sharing one table between instances of the same quality and ratio class (a reference-counted cache) would be bit-exact; not measured, a hypothesis.
* **EAX 1/2/3 environment tables** (`EAX_ENVIRONMENT_*` ids to parameters) are missing in `i3dl2.cpp`; the layer's `eax2_to_environment()` takes the *listener
  properties* an application sends, not an environment id. If the table appears, an `IKsPropertySet` facade can map ids too.
* **Doppler convention:** the layer relies on `nue_spatial_evaluate` returning `(c + vl)/(c + vs)` with velocities projected on listener -> source (checked by a test
  in `ds_device_tests.cpp`: an approaching source at c/10 plays 1/0.9 faster, a receding one 1/1.1).
* **Stereo balance pan:** DirectSound's 3D default on stereo is a balance law (the near channel stays at unity). That law is a 20-line function inside
  `placement.cpp`; it is not DirectSound-specific and could become `NUE_SPATIAL_BALANCE` in `audio_spatial.h` if other layers want it. Until then it stays here.
* `nue_resampler` output position after priming is within one output frame of the ideal one (the layer absorbs it in its cursor bookkeeping); a
  "start at fractional offset" call would remove the last bit of guessing.

## To the platform sessions (windows, linux, android, ios)

* **Endpoint channel count and mask.** Measured on this machine (Windows 11, Realtek stereo endpoint, SDL3 WASAPI): a stream opened with 6 channels reports
  `device_spec.channels == 6` from `nue_audio_stream_get_spec` (the platform converts), so the *device* spec of a stream is the format the stream was opened
  with, not the endpoint's. `NueSink` therefore reads `nue_audio_get_device_info(0).preferred.channels` and never asks for more channels than that, so the
  layer's own ITU down-mix (`nue_chanmix`) and spatial stage run instead of the platform converter (`SinkDesc::match_device_channels`, default on). Please
  confirm `preferred` is the endpoint's mix format on every platform (a 5.1 endpoint must say 6), and the channel mask if it can be exposed.
* **Default device changes.** `docs`/`audio.h` say streams on device 0 follow the system default. The layer reads latency once at open (`apply_output`);
  if the new device has a different latency or rate it would like a notification (`NUE_EVENT_AUDIO_DEFAULT_CHANGED` is informational only). A cheap answer
  is fine: the engine could re-read `nue_audio_stream_get_latency` when it gets that event.
* **Spatial audio backends** (`nue_spatial_backend_ops`): the layer passes `SpatialOptions::backend` straight through. A Windows backend (ISpatialAudioClient /
  Windows Sonic) belongs to the windows session once the audio session confirms the entry points; not started here.
* **Exclusive / low latency** (`NUE_AUDIO_LOW_LATENCY`) is supported by `SinkDesc::low_latency` and untested on real devices.

## Sinks per platform (all behind `OutputSink`; the layer ships one, the native stream)

The layer has no platform code: `make_nue_sink()` is a `nue_audio_stream` on the default device, so each platform needs its backend of the engine to meet what `ds_sink_tests.cpp`
checks (clock, latency, stop/close/reopen, a DirectSound cursor that moves at every 10 ms poll at the real-time rate). Requests, by owner:

* **nue-android:** AAudio/Oboe backend honouring `latency_ms`, `NUE_AUDIO_LOW_LATENCY` (the cursor logic is happy with any stable latency, it only needs it reported by
  `nue_audio_stream_get_latency`), and `nue_audio_get_device_info(0).preferred.channels` as the real route's channel count (headset vs speaker changes it).
* **nue-ios / macOS:** CoreAudio backend, same points; interruptions (`NUE_EVENT_AUDIO_INTERRUPTED`) must pause the stream with the position kept.
* **nue-linux:** PipeWire/ALSA through SDL3, same points.
* **nue-windows:** WASAPI is run here on one endpoint; exclusive mode and the endpoint mask are open.
* **nue-audio / all:** a way to run the conformance test on a device from a tool (`nue_dsound_endpoint_smoke` is the Windows-only start; it uses only `nue_audio_*`).

No owner needs to touch `legacy_dsound` for this.

## To the legacy-core work (planned; not started)

The guest-pointer facade of a recompiled 32-bit game is built (`dsound_guest.hpp`) on core's `nue::legacy::GuestMemory` (`include/nue_legacy/guest_memory.hpp`, `docs/GUEST_MEMORY.md`; the facade needs only `alloc`, `free`, `host`); what
`legacy_core` must provide besides `ArenaMemory`/`IdentityMemory` (core, done) is a call-token dispatcher for the
75 vtable slots (`DsoundGuestFacade::methods()`), `override_import(module, ordinal)` and host services (event signalling, window validation). The NFS Underground 2 port's own `guest::Memory` has four members (alloc, free, host, address_of); its `PortGuestMemory` has to derive from `GuestMemory` (the other members are trivial over `host()`).

## To the d3d9 / platform-api sessions

None. The layer does not touch the window, input or graphics. `SetCooperativeLevel(hwnd)` is validated with `IsWindow` in the Windows facade; the guest facade asks
`legacy_core` for the same check.
