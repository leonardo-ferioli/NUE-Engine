# STATUS (kept honest; updated with every commit that changes it)

Last update: 2026-12-26, NUE 0.2.1. Legend: **tested** = implemented and covered by passing automated tests, on the Windows development machine or in CI; **written** = code exists and compiles, NOT exercised by a test; **skeleton** = declarations or stubs only; **-** = nothing yet. Tests use the null backend or SDL3 with its dummy drivers unless a row says otherwise.

Each module's own document has the detail; when it and this page disagree, the one with the newer date is right.

Where NUE is going is in [ROADMAP.md](ROADMAP.md). The licence is AGPL-3.0-only or commercial ([LICENSING.md](../LICENSING.md)).

## At a glance

| What | Today | Still to do |
|---|---|---|
| Windows games (Direct3D 9, DirectSound, Win32, DirectInput) | the first game, a recompilation of *Need for Speed: Underground 2*, is drawn by the Direct3D 9 layer on Direct3D 11 and Vulkan, and its 64-bit port has run on an Android phone (Mali-G615), at 2K by the user's report of 2026-12-26 | the game's sound through the DirectSound layer; the Win32 and DirectInput layers with a real game |
| Xbox 360 | static recompiler (PowerPC to C++) and the console's XMA audio unit, in CI on Windows and Linux | kernel, threads and graphics; a port supplies them today |
| Xbox One | system layer, Direct3D 11.X, audio, network and console classes, in CI on Windows and Linux; the first game reaches its first scene that can be driven | a game played from start to end |
| Native runtime (window, input, audio, storage, power, memory) | tested on Windows and Linux with no window, sound card or GPU | runs on real devices outside Windows |
| Graphics and upscaling | NUE's own bgfx on Direct3D 11, Direct3D 12, Vulkan and OpenGL on Windows; ten upscalers checked on a GPU | frame generation; DLSS, FSR 3 and later; Metal |
| Audio | mixer, 3D sound, reverb and the decoders of the formats games shipped, XMA and WMA included | platform spatial sound |
| Platforms | Windows tested; Linux tested in CI; Android and iOS built in CI | Linux desktop and Steam Deck, the engine's own tests on a phone, iOS on a device, macOS |

## Pinned third-party

| Component | Version | Status |
|---|---|---|
| SDL3 | release-3.4.18 (commit 829a65d) | submodule, built static inside libnue, used by the SDL3 backend (tested with the dummy drivers) |
| NUE's own bgfx (bgfx, bx, bimg, bgfx.cmake, SPIRV-Cross) | nue-bgfx commit 4e25ce6 | submodule `third_party/nue_bgfx`, needed only by `NUE_WITH_GFX`, `NUE_WITH_LEGACY_D3D9` and the output of `NUE_WITH_LEGACY_D3D11X`; NUE's changes are commits in that repository, nothing is patched at configure time any more (`NUE_BGFX.md`) |

Code copied into the tree is listed per module in `docs/THIRD_PARTY_*.md` and `src/upscale/THIRD_PARTY_NOTICES.md`.

## Core + backends

| Module | Header | null backend | SDL3 backend | Tests |
|---|---|---|---|---|
| version, result names, last error, struct/ABI layout | base/core | tested | shared | test_base (x64 + x86) |
| init/shutdown (refcount, version check), allocator hooks, build info | core | tested | shared | test_core |
| log: levels, tag levels, stderr/file(rotating)/ring/callback sinks | core | tested | shared | test_core |
| config: typed store, INI load/save, declare/clamp, watchers | core | tested | shared | test_core |
| hashing (crc32, sha256), clocks, precise sleep, threads, mutex/cond/semaphore, TLS | core | tested (deterministic + real clock) | shared | test_core |
| events: queue, capacity policy, watchers, enable/flush/peek, lifecycle, engine loop `nue_app_run` | app | tested | - | test_events |
| displays, windows (modes, DPI, attach to native handle, snapshots, cursor ops) | window | tested | - | test_events |
| input state: keyboard, mouse, touch, gamepad (null devices), last-used device + glyph family, deadzone | input | tested | - | test_events |
| input not covered: sensors, haptics, text input/IME, mapping DB, rumble to real devices, joystick raw | input | written (forwarding) | - | - |
| built-in pad list: pads that SDL's database lacks, on every platform (8BitDo SN30 Pro as an Xbox 360 pad) | input | n/a | tested on the device on Windows (`PLATFORM_WINDOWS.md`); other platforms: written | - |
| audio devices + streams (push, callback, volume, pause on background, latency query/change, position, stats) | audio | tested | - | test_audio |
| audio conversion (format, channels, linear resampling, streaming resampler) | audio | tested | shared | test_audio |
| audio stream conversion path (device format != app format) | audio | written (null device always accepts the app format, so untested) | - | only via nue_audio_convert |
| mixer engine: static / ring / callback voices, pan law, gain ramps, pitch + resampling, buses, effects (low/high-pass, echo, reverb, compressor, callback), 3D (attenuation models, cone, doppler, left-handed), voice limit + priority stealing, ring cursors + notification positions, deterministic output, stream-attached mode | mixer | tested (15 cases, 350 checks) | n/a | test_mixer |
| mixer locking | mixer | one short mutex per mixer (render takes it per block), NOT lock-free; no allocation while mixing | n/a | - |
| VFS: roots, overlay mounts, normalisation, case-insensitive resolution, `\`->`/` | storage | tested | n/a | test_storage |
| files: open/read/write/seek/append/truncate/atomic save/load, 32-bit generation-checked ids, list/glob/stat/rename/remove | storage | tested | n/a | test_storage |
| async reads (worker pool, priority, events, cancel), manifest verification, hashes | storage | tested | n/a | test_storage |
| data import (directory source, resumable, verified, markers, progress/finish events) | storage | tested for PATH sources | n/a | test_storage |
| file mapping (`nue_file_map`): real read-only mapping (MapViewOfFile / mmap), unaligned offsets, outlives the file handle, heap-copy fallback for empty ranges / unmappable files, leaks released at shutdown; `NUE_CAP_MMAP_FILES` set | storage | tested (3 cases; Windows x64 + x86, and Linux x64 in CI; macOS arm64 compiled only) | n/a | test_storage |
| virtual address space service (`nue/vm.h`, 0.1.4): aligned reserve (4 GiB arena), commit/protect/decommit/release, host page size, bookkeeping of committed ranges | vm | tested (8 cases; Windows x64 + x86; 4 GiB arena, second arena, 4 threads); POSIX path (mmap, trim to alignment, MAP_FIXED decommit) run on Linux x64 in CI, compiled only for macOS arm64; the iOS EXEC refusal is not compiled by any build here | n/a | test_vm |
| upscaling / frame generation API (`nue/upscale.h`): provider registry, quality factors and render size, Halton jitter, input validation, handle lifetime. The providers are in the [Modules](#modules) table; no frame generator is implemented | upscale | tested with fake providers on a NOOP gfx | n/a | test_upscale |
| legacy guest memory contracts (`include/nue_legacy/guest_memory.hpp`, `guest_cpu.hpp`): `GuestMemory`, `ArenaMemory` (64-bit hosts: arena on `nue/vm.h`, allocator, 4 KiB software page table, masked arenas), `IdentityMemory` (32-bit hosts), abstract `GuestCpu` | legacy | tested (10 cases: x64 376 checks incl. the real 4 GiB arena, x86 101 checks with IdentityMemory); also run on Linux x64 in CI, macOS compile-checked only; `GuestCpu` is a contract (implemented by the port runtime) | n/a | test_guest_memory |
| installed SDK: `cmake --install` of every preset, `find_package(nue)` (nue::nue, nue::entry, nue::assets, SDL3 for static SDKs, tools, docs), external consumer `samples/consume_sdk` | cmake | tested on Windows x64 and x86 (static CRT) by ctest `nue_sdk_install`: install tree complete, consumer configured, built and its 3 tests run; shared SDK (DLL) installed and consumed by hand on Windows x64 (3 consumer tests passed; not in ctest); `nue_sdk_install` also passes on Linux x64 in CI; Android and iOS: not tried | n/a | tests/sdk_install.cmake |
| ABI guard (the `ptr32` reference is at audio API 9 since 2a1da9e; the last finished CI run on `main` is older and still shows `windows-x86` failing, see [CI](#ci)): struct sizes/offsets, enum values, constants and function names of `include/nue/*.h` against committed references (`ptr64`, `ptr32`), version-bump rules per group (core, texture, assets) | all headers | tested (Windows x64 and Linux x64; the `ptr64` table also satisfied by Zig/clang static asserts for Linux x64/arm64, Android arm64 headers and macOS arm64; `ptr32` for Windows x86, Linux armhf; i386 System V has other alignments and no table) | n/a | test_abi, tools/abi |
| import from URI / picker (SAF, iOS) | storage | written (the Android and iOS layers have `import` ops; no real picker or URI has been used) | n/a | - |
| power: info, thermal/power events, request bookkeeping, thread helpers + perf hints (platform ops forwarded) | power | tested without a platform layer (reports honestly "not honoured") | n/a | test_events |
| system info + capability flags | system | tested (generic values) | n/a | test_diag |
| gfx: renderer list, PREPARE mode lifecycle (resize/suspend/resume/listeners/destroy), NOOP renderer | gfx | tested | n/a | test_events |
| SDL3 backend: displays + modes, windows (create, size, mode, DPI, safe area, native handle, attach HWND/X11 where SDL allows), cursor clip/relative, text input, keyboard/mouse/touch/gamepad event translation, gamepad state/rumble/LED/sensors/mappings, device sensors, audio devices + streams (SDL converts formats), lifecycle events, fullscreen policy under gamescope | all | - | tested with the dummy video/audio drivers (windows, events, audio callback, mixer on a real SDL stream, gamepad API without devices) | test_sdl3 |
| SDL3 backend: real displays/GPU surfaces/devices, hot-plugged gamepads, IME, touch, sensors, X11/Wayland/Android/iOS behaviour | all | - | **written, not run** on any real device | - |
| gfx MANAGED mode (bgfx init/reset/frame/shutdown, renderer choice + config, suspend/resume, device lost/reset, capture, caps, tex caps, GPU budget, shader cache dir, bgfx log routing), `-DNUE_WITH_GFX=ON` | gfx | **implemented**; tested on NOOP (bgfx Noop renderer, null backend) and on **real Direct3D 11, Vulkan, Direct3D 12 and OpenGL** (Windows x64, hidden windows, pixels read back); `GFX.md` section 10 | Windows x64 on the dev machine (AMD iGPU); Linux: only the Noop lifecycle test, in CI; Android: the engine's own tests have not run on a device, but the game port has run on a Mali-G615 phone with Vulkan (`src/legacy/d3d9/docs/D3D9_BGFX.md`); iOS (Metal): built by CI, **not run** | nue_gfx_test_lifecycle, nue_gfx_smoke, nue_gfx_gpu_offscreen, nue_gfx_gpu_frame_buffer_reuse, nue_gfx_gpu_draw_state, nue_gfx_gpu_draw_state_d3d, nue_gfx_gpu_anisotropy, nue_gfx_gpu_uploads, nue_gfx_gpu_transient_textures, nue_gfx_local_renderers_hidden (label gpu, manual) |
| memory info + budgets (policies, config overrides, eviction hooks, pressure events, per-class defaults) | memory | tested (simulated machines) | n/a | test_memory |
| memory info from a real machine | memory | from the platform layers (`memory_info`/`memory_info_ex`); the generic layer reports nothing | n/a | test_memory (sanity only) |
| timers (`nue_timer_*`), frame limiter | core | tested (virtual clock + a real-time smoke test) | shared | test_hooks |
| refresh-rate / frame-limit requests, screen keyboard, glyph override, TDP fields, platform class flags, suspend/audio-interruption events | window/input/power/system/app | tested at API level; real effect needs the platform layers (`window_request_refresh`, `screen_keyboard`, `system_info`, `power_*`) | - | test_hooks |
| GPU capability probe (`nue_gpu_probe`, `nue_gfx_get_gpu_caps`) | gfx | platform `gpu_probe` (all four layers have one) or the conservative table (`probed = false`); `nue_gfx_get_gpu_caps` merges the live bgfx caps per format family (incl. `NUE_FMTSUP_EMULATED`) | live merge run on D3D11 only | test_hooks, nue_gfx_local_renderers_hidden |
| init order (pre_init -> storage -> settings -> backend -> platform), appended platform-ops fields guarded by struct_size | core | tested | n/a | test_hooks, all suites |
| diag: reports, notes, breadcrumbs, asserts, counters, frame stats, Chrome trace | diag | tested | n/a | test_diag |
| diag: crash handler installation | diag | core side written; the platform layers provide `crash_install` (state per platform in `PLATFORM_*.md`) | n/a | test_diag (reports "unsupported") |
| C++ wrapper (`nuepp`: Result/Expected, Context, Mutex/Thread/Timer, Window, Gfx, AudioStream, Mixer, File/vfs, config, Budget; builds without exceptions on non-Windows) | nuepp | tested (79 checks; -fno-exceptions only enforced off Windows) | n/a | test_wrapper |
| samples (hello_window via `nue::entry`, hello_audio, hello_input) | - | built by CI and by me, **never run** (they open windows / make sound) | - | - |
| `nue::entry` stub (`nue_main` -> `main`/SDL_main) | entry | built and linked into hello_window; **not run** | - | - |

## Modules

All of these are built and tested in the default presets unless the row names an option.

| Module | State | Not done or not verified | Details |
|---|---|---|---|
| Audio processing (`nue::audio`): codecs (Xbox 360 XMA1 / XMA2 and WMA 1 / 2 in ASF since audio API 8 and 9), resampler, dynamics, loudness, reverb, spatial, performance mode, effects | tested on Windows x64 and Linux x64 | Android arm64 compiled, not run; platform spatial sound backends; ADM and IAMF; voice chat helpers | `AUDIO.md` |
| NUE's own bgfx: Direct3D 11 style rendering on Vulkan (`<bgfx/nue_d3d.h>`), cheaper Vulkan draws, GPU time per render pass (`NUE_WITH_GFX`) | `nue_gfx_gpu_offscreen`, `nue_gfx_gpu_frame_buffer_reuse` and `nue_gfx_gpu_draw_state` (label gpu) on Windows; the fork has its own tests in its repository | a run on a phone by the engine's own tests | `NUE_BGFX.md` |
| Textures (`nue_texture`): formats, planner, codecs, DDS and KTX2, cold conversion, cache | tested on Windows x64 and x86, and on Linux x64 in CI; quality checked on 6119 textures of the game on Windows | not wired into the Direct3D 9 layer; NEON build not run; decoders for ETC2 RGB-A1, PVRTC 2bpp, PVRTC2 and ATC | `TEXTURE.md` |
| Assets (`nue::assets`): NFSU2 BUN and LZC, JDLZ, `.nuepack` | tested on Windows and on Linux x64 in CI; the round trips on the game's own files only on Windows | - | `ASSET_FORMATS.md`, `NUEPACK.md` |
| Upscalers, spatial: bilinear, bicubic, Lanczos, CAS, FSR 1, NIS, SGSR 1 (`NUE_WITH_GFX`) | checked on a GPU against a CPU reference: Direct3D 11, Direct3D 12 and Vulkan, Windows x64, AMD integrated GPU | OpenGL, GLES, Metal, other GPU vendors | `src/upscale/README.md` |
| Upscalers, temporal: FSR 2.2.1, SGSR 2, Arm ASR (`NUE_WITH_GFX`) | checked on a GPU on the same three APIs | Metal, other GPU vendors | `src/upscale/README.md` |
| Intel XeSS | runs on Direct3D 12, but its output is wrong on the AMD GPU here, so it is offered on Intel GPUs only | never checked on an Intel GPU; Direct3D 11 and Vulkan not wired | `src/upscale/README.md` |
| Adreno Neural Fusion, Apple MetalFX | written, **never run** | - | `src/upscale/README.md` |
| FSR 3, DLSS | registered, never available | the implementation | `src/upscale/README.md` |

## Legacy layers

All are off by default. CI builds the Direct3D 9 layer (`*-gfx` presets), the Xbox 360 module and the Xbox One layers (Direct3D 11.X in a workflow of its own, `legacy-d3d11x.yml`); **it does not build the DirectSound, Win32 and DirectInput layers**, which are tested on the development machine only.

| Layer | Option | State | Not done or not verified | Details |
|---|---|---|---|---|
| Direct3D 9 | `NUE_WITH_LEGACY_D3D9` | state and format tests match the system runtime; real captures of the game drawn on Direct3D 11 and Vulkan; drop-in `d3d9.dll`; the 64-bit game port has run on a Mali-G615 phone, at 2K by the user's report of 2026-12-26 | scissor rectangle, user clip planes, two-sided stencil, sRGB, queries, volume textures; Direct3D 12, OpenGL and Metal | `src/legacy/d3d9/docs/D3D9_BGFX.md` |
| DirectSound | `NUE_WITH_LEGACY_DSOUND` | 296 comparisons with the system DirectSound, no differences; drop-in `dsound.dll` | not heard in a real game; guest facade not wired to a real guest; EAX property sets, `DirectSound8`, capture; not run outside Windows | `LEGACY_DSOUND.md` |
| Win32 subset | `NUE_WITH_LEGACY_WIN32` | tested headless and compared with real Windows | not run with a real game; the facade stays in the game's project | `LEGACY_WIN32.md` |
| DirectInput 8 | `NUE_WITH_LEGACY_WIN32` | device model tested headless | controller action maps are unmapped | `LEGACY_WIN32.md` |
| Xbox 360 | `NUE_WITH_LEGACY_X360` | recompiler and memory bridge work on a synthetic guest, tested in CI on Windows and Linux; 1476 of 1478 Xenia instruction tests pass (142,292 of 170,464 in the larger xenia-canary set); the console's XMA unit (`XmaUnit`) passes its own tests, and in one game's port a minute of play decoded 202,345 frames with none damaged (reported by the port, 2026-12-24) | kernel, threads, graphics, the XAudio driver calls, a run on arm64; **no game runs on NUE alone**: a port supplies what is missing | `LEGACY_X360.md` |
| Direct3D 11.X (Xbox One) | `NUE_WITH_LEGACY_D3D11X` | the tests without a GPU pass in CI on Windows and Linux, the console's interface over `NUE_WITH_LEGACY_XONE` included; 16 drawings and a sample of a game's shaders give the pictures of the PC's Direct3D 11 (Vulkan, AMD integrated GPU, Windows, run by hand on 2026-12-26 with the same bgfx sources, before they became the submodule); all 6,115 shaders of a game are translated; the first game reaches its first scene that can be driven | no game played from start to end; Android ARM64 only compiled; drawing on Linux, on a phone or on another GPU; BC textures and geometry shaders where the GPU has none | `LEGACY_D3D11X.md` |
| Xbox One | `NUE_WITH_LEGACY_XONE`, and `_AUDIO`, `_NET` and `_XBOX` after it for each module | system layer (image, imports, threads), audio, network and console classes, tested in CI on Windows and Linux; on Linux most of the tests that ask the real Windows compare with the answers recorded in the Windows job | graphics are the row above. No game played from start to end, nothing run on a phone or on another GPU. In CI the WASAPI comparison is skipped, and the collections test compares nothing on Linux | `LEGACY_XONE.md`, `LEGACY_XONE_AUDIO.md`, `LEGACY_XONE_NET.md`, `LEGACY_XONE_XBOX.md` |

## Consoles of the roadmap, steps 4 to 9

All off by default. One table per processor family, kept by the team of that family; a cell says **tested**, **written**, **skeleton** or **-** as in the legend at the top. The recompiler is one per family and is shared by its consoles.

### x86-64 (step 4)

| Console | Recompiler | Loader | Bridge | System | Graphics | Audio | Input | Network | Not done or not verified | Details |
|---|---|---|---|---|---|---|---|---|---|---|
| PlayStation 4 | - | - | - | - | - | - | - | - | | |

### PowerPC (step 5)

| Console | Recompiler | Loader | Bridge | System | Graphics | Audio | Input | Network | Not done or not verified | Details |
|---|---|---|---|---|---|---|---|---|---|---|
| PlayStation 3 | - | - | - | - | - | - | - | - | | |
| Wii U | - | - | - | - | - | - | - | - | | |
| Wii | - | - | - | - | - | - | - | - | | |
| GameCube | - | - | - | - | - | - | - | - | | |

### x86 (step 6)

| Console | Recompiler | Loader | Bridge | System | Graphics | Audio | Input | Network | Not done or not verified | Details |
|---|---|---|---|---|---|---|---|---|---|---|
| Xbox | - | - | - | - | - | - | - | - | | |

### MIPS (step 7)

| Console | Recompiler | Loader | Bridge | System | Graphics | Audio | Input | Network | Not done or not verified | Details |
|---|---|---|---|---|---|---|---|---|---|---|
| PlayStation | - | - | - | - | - | - | - | - | | |
| PlayStation 2 | - | - | - | - | - | - | - | - | | |
| PSP | - | - | - | - | - | - | - | - | | |
| Nintendo 64 | - | - | - | - | - | - | - | - | | |

### ARM (step 8)

| Console | Recompiler | Loader | Bridge | System | Graphics | Audio | Input | Network | Not done or not verified | Details |
|---|---|---|---|---|---|---|---|---|---|---|
| Switch | - | - | - | - | - | - | - | - | | |
| Nintendo 3DS | - | - | - | - | - | - | - | - | | |
| Nintendo DS | - | - | - | - | - | - | - | - | | |
| Game Boy Advance | - | - | - | - | - | - | - | - | | |

### SuperH and 8-bit (step 9)

| Console | Recompiler | Loader | Bridge | System | Graphics | Audio | Input | Network | Not done or not verified | Details |
|---|---|---|---|---|---|---|---|---|---|---|
| Dreamcast | - | - | - | - | - | - | - | - | | |
| Saturn | - | - | - | - | - | - | - | - | | |
| Game Boy | - | - | - | - | - | - | - | - | | |
| Game Boy Color | - | - | - | - | - | - | - | - | | |

## Platforms

| Platform | Layer | Status |
|---|---|---|
| Windows x64 / x86 | `src/platform/windows` | tested on Windows. x64 is green in CI; on x86 only the ABI guard fails (see above). 64-bit is the target, 32-bit is not one for now. See `PLATFORM_WINDOWS.md` |
| Linux x64 | `src/platform/linux` | all 42 tests of the `linux-x64` preset pass in CI on Ubuntu; the layer's own tests also pass on Alpine (musl) and Arch. **Not verified**: a real desktop session, gamescope, a Steam Deck. See `PLATFORM_LINUX.md` |
| Android arm64 | `src/platform/android`, `android/` | the engine AAR and the sample APK build with the NDK, 16 KB alignment and JNI entry points checked, 12 host test suites. **Not verified**: the engine's sample and tests have not run on an emulator or device; the game port, in its own repository, has run on a Mali-G615 phone. See `PLATFORM_ANDROID.md` |
| iOS arm64 | `src/platform/ios` | built by Xcode in CI (device, simulator, xcframework, with and without gfx), host logic tests pass. **Never run** on a device or simulator. See `PLATFORM_IOS.md` |

## CI

Last finished `ci` run on `main`: 21541af (2026-12-25). Passing: `windows-x64`, `windows-x64-gfx`, `windows-x64-x360`, `linux-x64`, `linux-x64-x360`, `linux-musl`,
`linux-arch-steamos-standin`, `android-arm64`, `android-arm64-gfx`, `ios-arm64` and `ios-arm64-gfx`. The `android` workflow passes on `main` at 4f30f13 (2026-12-26).

Failing in that run, each with the change merged since:

| Job | Why it failed | Merged since |
|---|---|---|
| `windows-x86` | `nue_test_abi`: the audio group of the `ptr32` reference was out of date | the reference at audio API 9 (2a1da9e) |
| `linux-sanitizers` | LeakSanitizer reported leaks in the Linux layer's tests | libdbus stays loaded once opened (18a8160) |
| `linux-flatpak` | `ninja: error: unknown target 'install'` | a Flatpak manifest without `ninja install` (a68aad0) |
| `linux-packaging` | the packaging job ended with an error | the redistributables are built in Ubuntu 22.04 (4dc392b) |

**Not verified:** no `ci` run has finished on `main` since those changes. The runs of 2026-12-26 are queued, so whether the four jobs pass now is not known.

## Known gaps / decisions pending

* The SDL3 backend has no raw-joystick support for devices SDL cannot map as gamepads, no capture streams, no haptics (platform ops own phone vibration), no real-device validation.
* `nue_gfx` MANAGED mode needs `-DNUE_WITH_GFX=ON` (default OFF; bgfx is a recursive submodule). See `GFX.md`.
* The i386 System V layout (`alignof(uint64_t) == 4`) has no ABI table; nothing in the supported matrix builds for it.
* The null backend's audio device accepts any format; conversion inside streams is only exercised when a real backend negotiates another format.
* Timestamp domain: the null backend in deterministic mode replaces the engine clock; the SDL3 backend will use the OS monotonic clock.
