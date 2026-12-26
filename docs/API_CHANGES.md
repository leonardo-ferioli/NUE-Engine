# API changes

Rules: while the API is < 1.0 additive changes are announced here and by message to the platform sessions; breaking changes are
avoided and, when unavoidable, listed under "Breaking" with the migration. Platform sessions request changes in
`docs/REQUESTS_<platform>.md` (or by message); the core session decides and records the answer here.

## 0.1.0 (draft, first commit)

Initial public headers: base, core, app, window, input, audio, mixer, storage, power, system, gfx, diag, entry, null_backend.
Internal contracts for implementers: `src/core/internal/backend.h` (devices) and `src/core/internal/platform_ops.h` (per-OS layer).

## Without a version bump (behaviour and tooling, no change of the C layout)

* `nue_file_map` is a real memory mapping now (MapViewOfFile / mmap) instead of a heap copy; `emulated` stays `NUE_TRUE` only for empty ranges and files the OS cannot map. A mapping survives
  `nue_file_close`; `nue_file_unmap` rejects pointers that are not live mappings. `NUE_CAP_MMAP_FILES` is reported. Documented in `include/nue/storage.h`.
* ABI guard (`tests/test_abi.cpp`, `tests/abi/reference`, `tools/abi`): from now on any change of the public layout needs a version bump, see `docs/ABI.md` 3.2.
* The SDK installs completely (`nue::entry`, `nue::assets` exported under those names, tools, docs, SDL3 for static SDKs) and `samples/consume_sdk` proves it, see `docs/ABI.md` 3.1.
* `nue_cursor_set_visible(false)` now holds on Windows whatever device moves the pointer (touch screen reporting as an HID mouse, pen, synthesized mouse events). SDL3 only hides the arrow
  while it has a mouse-focus window and otherwise falls back to the default arrow, so the SDL3 backend subclasses its windows and answers `WM_SETCURSOR` (client area) with
  `SetCursor(NULL)` while the application keeps the pointer hidden (`src/platform/sdl3/cursor_win32.cpp`). Applied at once on hide/show. Links `comctl32`. Other platforms unchanged.
* `nue_sleep_until_ns` / `nue_sleep_ns` on Windows no longer depend on a platform layer or on `nue_init`: the core waits on a per-thread (high resolution when the OS has it, Windows 10 1803+)
  waitable timer until 0.5 ms before the deadline, then yields until it (`NUE_SLEEP_PRECISE`); `NUE_SLEEP_COARSE` does one timer wait and returns. The old generic path (`sleep_for` + 1.5 ms)
  overshot ~1.8 ms per call. A platform layer's `sleep_until` still has priority. New test `precise_sleep_wakes_on_time_for_1_to_16_ms` prints mean/median/p99/max over 1000 sleeps.
* Precise sleeps again (`nue_sleep_until_ns` / `nue_sleep_ns` with `NUE_SLEEP_PRECISE`, `nue_frame_limiter_wait`), no API change:
  * Windows: the thread runs at `THREAD_PRIORITY_TIME_CRITICAL` from the timer wait until 15 us before the deadline (only raised, restored to what it was; waits under 0.1 ms and
    `NUE_SLEEP_COARSE` are not touched; environment variable `NUE_SLEEP_BOOST=0` turns it off), and the last stretch is a busy wait (`YieldProcessor`) instead of yields. With every
    core busy a normal-priority thread was run tens of ms after its timer fired and each yield gave its slice away. Standalone bench of the same algorithm on a 16-thread machine,
    300 sleeps of 1..16 ms: idle, median overshoot 0.2 us before and after; with 32 busy threads, median ~50 ms before, 0.2 us after (mean 8-250 us: between two sleeps the
    caller is an ordinary thread). The raise also wraps a platform layer's `sleep_until` on Windows.
  * Other hosts without a platform layer's `sleep_until` (Android, iOS, macOS): the busy wait before the deadline follows how late the OS really wakes the thread (last peak,
    decaying 1/8 per sleep; 50 us to 1.5 ms) instead of a fixed 1.5 ms of yields, and it is a CPU pause loop. Not measured on those hosts.
  * New test `precise_sleep_holds_with_every_core_busy` (two busy threads per hardware thread; on Windows the median must stay under 1 ms); the first test's median limit is 1 ms again.
* `NUE_SLEEP_COARSE` is one OS wait on every host, as `core.h` says: it no longer goes to a platform layer's `sleep_until`, whose busy end (0.2 ms on Windows, 0.15 ms on Linux) was most of
  a short sleep. Such a sleep may now end up to one step of the OS timer late (0.5 ms on Windows) instead of on the dot; code that needs the instant asks for `NUE_SLEEP_PRECISE`.
  New test `coarse_sleep_rests`: the processor time of 500 sleeps of 0.2 ms.
* `nue_init` creates the upscale provider registry once (`nuei::upscale_registry_init`, after the diag subsystem, before any gfx can exist): `nue_upscale_builtin_providers()` of the upscale module runs then, so a builtin provider can register `nue_gfx_add_pre_device_hook` / `nue_gfx_add_vulkan_extension` (Streamline's slInit for DLSS, the instance/device extensions ANF asks for) before `nue_gfx_create` makes the device. Idempotent; the registry survives `nue_shutdown`. `nue_upscale_builtin_providers()` runs under the core's init lock and must not call `nue_init` / `nue_shutdown`. No public API change.
* Portable mode (explicit `user_data_path`) keeps cache, settings and temp below it even when a platform layer is linked (the platform layer is not asked for those roots).

## 0.2.2 (additive; core, requested by the assets session and the PGR4 port)

* `storage.h`: `nue_vfs_mount_provider(root, name, ops, userdata, flags)` with `nue_vfs_provider_ops` (`stat`, `open`, `read_at`, `close`, `list`, `release`): read-only files served by functions of the application, stacked with the directories of a root like any other mount. Every reading function works on them (`nue_file_*`, `nue_io_*`, hashes, manifests, listings); `nue_file_map` gives a copy, and what asks for a native path answers `NUE_ERR_UNSUPPORTED`. Existing calls behave as before. Tests: `provider_stacks_with_directories`, `provider_files_read_like_any_other`.

## 0.2.1 (additive; core, requested by the legacy-d3d9 session)

* `gfx.h`: `nue_gfx_take_render_thread(gfx)`: the calling thread becomes the render thread of a MANAGED context, so a game that created `nue_gfx` on its main thread can run the Direct3D 9 translation, `nue_gfx_present`, `nue_gfx_apply_pending` and `nue_gfx_reset_device` on a worker (and take it back before `nue_gfx_destroy`). The hand-over is the caller's to order (queue, join); the [any] functions (resize, suspend, resume) keep recording when called from the event thread. `NUE_ERR_UNSUPPORTED` for PREPARE contexts and for `NUE_GFX_SINGLE_THREADED`. The internal render-thread id is now an atomic. New test `take_render_thread_moves_the_render_thread`.

## 0.2.0 (general release: everything integrated in `main` up to this point)

The first general version of NUE-Engine. The core API is 0.2.0 (`NUE_API_VERSION` = 0.2.0, the encoded core ABI version is 8192); no C layout changed against 0.1.14, the minor number only marks the release. Modules keep their own counters (assets 3, audio 7, texture 2). Integrated into `main` for this release (each branch by its own session; the history keeps the merge commits):

* core: engine core, null and SDL3 backends (hidden cursor on Windows, precise sleeps, keyboard presence, log level variable, documents root), upscale API 0.1.6 to 0.1.13 (provider ids FSR 1/2/3/4, XeSS, DLSS, Arm ASR, MetalFX spatial/temporal, SGSR 1/2, ANF), gfx native access (D3D11, D3D12, Vulkan and, compile-checked only, Metal), registry init in `nue_init`.
* gfx: bgfx module, native access patch, `ios-arm64-gfx` preset and CI job.
* upscale: the upscale module with 16 providers (spatial shaders; FSR 2.2.1 on bgfx compute with HDR / inverted depth; SGSR; Arm ASR; ANF; XeSS on D3D12; MetalFX) and the vendor runtimes `libxess.dll` and `libanf.so` with their licences (user decision).
* audio: codecs, DSP, spatial audio (module version 7), the `nue_audio` tool.
* android: Android backend, AAR, `android-roots` (user root = app external files folder, read-only `documents` root).
* ios, windows, linux platform layers; Linux packaging and extra CI checks (sanitizers, musl, Flatpak, AppImage, SteamOS stand-in).
* assets (nuepack 1.1, original file offsets in pack export, module version 3) and texture (cold conversion, module version 2).
* legacy layers: Direct3D 9 on bgfx (`legacy-d3d9`), DirectSound (`legacy-dsound`, over `GuestMemory`) and Win32 subset + DirectInput 8 (`legacy-win32`, over `GuestMemory`), all behind `NUE_WITH_LEGACY_*` options.
* CI: the Windows jobs use the clang of the image's Visual Studio (STL1000 fix).
* gfx (behaviour, from the Android port): a suspended context really stops using its surface (`BGFX_RESET_SUSPEND` plus two frames so bgfx's render thread finishes the frame it was presenting before the surface is destroyed); `nue_gfx_present` keeps running frames while suspended. Fixes a driver crash when leaving the app on Android (Vulkan, Mali).

Known and left aside: `windows-x86` (the `ptr32` ABI reference of `audio` is stale; 32-bit is not a target for now). Verification of this release is the GitHub CI of the tagged commit; nothing of it was built locally.

## 0.1.14 (additive; core, requested by the nuepack-vfs session of the port)

* `storage.h`: `NUE_ROOT_DOCUMENTS` = 6 appended to `nue_root_kind`, and a read-only VFS root `documents` (`documents:NUE Recomp/<game>/...`), mounted only when the user's Documents folder exists (`nue_vfs_has_root("documents")`; `nue_vfs_get_root_path("documents", ...)` gives the native path). NUE never writes or creates anything there (writes and `nue_vfs_remove_tree` are refused). Resolution: environment variable `NUE_DOCUMENTS_DIR` > the platform layer's `storage_root(NUE_ROOT_DOCUMENTS)` > the core's OS rule: Windows `SHGetKnownFolderPath(FOLDERID_Documents)` (follows OneDrive redirection; `%USERPROFILE%\Documents` only as a fallback), macOS `~/Documents`, Linux `XDG_DOCUMENTS_DIR` (environment, then `~/.config/user-dirs.dirs`, then `~/Documents`). Android and iOS: the platform layers must answer `NUE_ROOT_DOCUMENTS` in `storage_root` (iOS: the app's Documents folder; Android: shared storage Documents with the SAF grant or the import picker); until they do nothing is mounted. `NUE_INIT_DETERMINISTIC` runs mount it only through `NUE_DOCUMENTS_DIR`. The `user` root rules (org/app per host) are unchanged. New test `documents_root_is_read_only_and_follows_the_override`.

## 0.1.13 (additive; core, requested by the upscale module)

* `upscale.h`: three more provider ids appended after `NUE_UPSCALER_METALFX_TEMPORAL`: `NUE_UPSCALER_SGSR1` = 16 (Qualcomm Snapdragon Game Super Resolution 1, spatial), `NUE_UPSCALER_SGSR2` = 17 (SGSR 2, temporal), `NUE_UPSCALER_ANF` = 18 (Qualcomm Adreno Neural Fusion, ML, Android + Adreno only). Names "Snapdragon GSR 1", "Snapdragon GSR 2", "Adreno Neural Fusion"; keys `sgsr1`, `sgsr2`, `anf`. `NUE_UPSCALER_AUTO` order is now DLSS, FSR 4, ANF, XeSS, MetalFX Temporal, FSR 3, SGSR 2, Arm ASR, FSR 2, MetalFX Spatial, SGSR 1, FSR 1, NIS, ... (unregistered or unavailable providers are skipped). The core ships no provider for them.

## 0.1.12 (additive; core, requested by the upscale module)

* `upscale.h`: three provider ids appended after `NUE_UPSCALER_DLSS` (existing values unchanged): `NUE_UPSCALER_ARM_ASR` = 13 (Arm Accuracy Super Resolution, temporal), `NUE_UPSCALER_METALFX_SPATIAL` = 14 and `NUE_UPSCALER_METALFX_TEMPORAL` = 15 (Apple MetalFX, Metal renderer only). Names "Arm ASR", "MetalFX Spatial", "MetalFX Temporal"; keys `arm_asr`, `metalfx_spatial`, `metalfx_temporal`. `NUE_UPSCALER_AUTO` order: DLSS, FSR 4, XeSS, MetalFX Temporal, FSR 3, Arm ASR, FSR 2, MetalFX Spatial, FSR 1, NIS, ... (a provider that is not registered or not available is skipped, as before). The core ships no provider for them; they come from the upscale module.

## 0.1.11 (additive; core, requested by the upscale module)

* `upscale.h`: `nue_upscale_inputs.color_width` / `color_height` appended (the real size of the colour texture when it differs from `nue_upscale_get_render_size`: a game that picks its own resolution, a CUSTOM scale rounded by a pixel; 0, 0 = the handle's render size, must be >= 0). Spatial providers accept any size; for temporal providers `nue_upscale_dispatch` refuses a size that is not the render size (`NUE_ERR_INVALID_ARGUMENT`).

## 0.1.10 (additive; core, requested by the upscale module)

* `upscale.h`: `nue_upscale_inputs.output_x` / `output_y` appended after `reserved` (top-left corner of the destination rectangle inside `output`, e.g. a letterbox; the size is `nue_upscale_desc.output_width/height`; 0, 0 = whole target; must be >= 0). `nue_upscale_dispatch` copies the caller's inputs into a full-size struct before calling the provider, so older callers (struct_size of 0.1.9) give providers 0, 0.

## 0.1.9 (additive; core, authorised by the user for the upscalers: offscreen context and native access)

* `gfx.h`: flag `NUE_GFX_OFFSCREEN` (a real renderer with no window and no swap chain; width and height required; checked by the core, bgfx init without a native window is the gfx
  module's); native access for vendor upscalers and frame generators: `nue_gfx_native_texture` + `nue_gfx_get_native_texture`, `nue_gfx_native_pass` + `nue_gfx_native_pass_fn` +
  `nue_gfx_schedule_native_pass` (D3D11, D3D12, Vulkan, Metal; needs a small bgfx patch, gfx module), `nue_gfx_add_pre_device_hook` / `nue_gfx_remove_pre_device_hook` (run inside
  `nue_gfx_create` right before the device exists, e.g. Streamline's slInit), `nue_gfx_add_vulkan_extension` (extra instance / device extensions).
* Internal: `GfxBackend` appended nullable `native_texture` and `schedule_native_pass`; `nuei::gfxi::run_pre_device_hooks` / `extra_vulkan_extensions` (src/core/gfx.cpp). The entry points answer
  `NUE_ERR_UNSUPPORTED` until the gfx module fills the table entries. Tests: `nue_test_gfx_native` (NOOP only).
* gfx module (table entries filled in, no layout change): `NUE_GFX_OFFSCREEN` on Direct3D 11 / 12 / Vulkan; `nue_gfx_get_native_texture` and `nue_gfx_schedule_native_pass` on Direct3D 11 / 12 /
  Vulkan through a bgfx patch (`docs/GFX.md` section 10). Behaviour to know: the Vulkan queue family index of a native pass is `nue_gfx_native_pass.reserved[0]`;
  `nue_gfx_get_native_texture` is also legal inside a native pass (that runs on bgfx's render thread); `nue_gfx_native_texture.state` is only filled inside a pass (0 outside); bgfx views
  240..255 are reserved by the engine (`docs/GFX.md`).

## 0.1.8 (additive; core, requested by the upscale module: menu helper)

* `upscale.h`: `nue_upscale_settings`, `nue_upscale_settings_load/save` (config keys `gfx.upscale.*`), `nue_upscale_create_from_settings` (falls back like AUTO when the saved provider is
  not available on this device), `nue_upscaler_key / nue_upscale_quality_name / nue_framegen_name` and the matching `*_from_key / *_from_name`. Behaviour: `nue_upscale_create` lowers a
  requested frame generation level to what the provider it ended on offers (AUTO). The game's menu stays in the game; see `UPSCALING.md`.

## 0.1.7 (additive; core, requested by the upscale module)

* `upscale.h`: constant `NUE_UPSCALE_OUTPUT_BACKBUFFER` (0xFFFFFFFE) for `nue_upscale_inputs.output`: the provider writes directly into the backbuffer. Dispatch validation accepts it like any texture id.

## 0.1.6 (additive; core, requested by the user: FSR, frame generation, every upscaler up to NVIDIA's)

* New header `include/nue/upscale.h` (included by `nue.h`), design in `UPSCALING.md`: `nue_upscale_list` (providers with caps, renderers, version, availability and the reason when not available), `nue_upscale_create/destroy`
  (`nue_upscale_desc`: provider or AUTO, quality mode, output size, `provides` = the inputs the app can supply, frame generation level), `nue_upscale_get_render_size`, `nue_upscale_set_output_size/quality/framegen`,
  `nue_upscale_quality_scale`, `nue_upscale_get_jitter_phase_count`, `nue_upscale_get_jitter` (Halton 2,3), `nue_upscale_dispatch` (`nue_upscale_inputs`: colour, depth, motion, exposure, reactive, output as bgfx texture ids),
  `nue_upscale_get_stats`, `nue_upscaler_name`; enums `nue_upscaler` (NONE, BILINEAR, BICUBIC, LANCZOS, CAS, FSR1, NIS, FSR2, FSR3, FSR4, XESS, DLSS, plugin range), `nue_upscale_quality`, `nue_framegen_mode`.
* Internal contract for providers (gfx session, plugin modules): `src/core/internal/upscale_provider.h` (`nue_upscaler_ops`, `nue_internal_register_upscaler`). Only `NONE` ships in the core: **no real upscaler exists yet**.
  Tests: `nue_test_upscale` (fake providers, NOOP gfx). Handles die with their `nue_gfx`.

## 0.1.5 (additive; core, requested by the port's touch HUD)

* `input.h`: `nue_keyboard_is_present`, `nue_keyboard_get_count` (hardware keyboards only: an on-screen keyboard never counts). `app.h`: events `NUE_EVENT_KEYBOARD_ADDED` / `NUE_EVENT_KEYBOARD_REMOVED`
  (`payload.key.device_id`; ADDED is also sent for keyboards present at startup). `null_backend.h`: `nue_null_set_keyboard_present` (default present).
* Per platform: Windows / Linux / macOS from SDL's keyboard list (laptop built-in keyboards count); iOS from GameController keyboards (hardware only, the soft keyboard is not one);
  **Android: SDL3 3.4 does not enumerate keyboards, so the count is 0 even with a Bluetooth keyboard** (and 0 with the soft keyboard up, which is the wanted half). An Android platform layer
  that reads `InputDevice` can supply the real count through `nue_backend_input::keyboard_count` later.
* Behaviour without a version change of the layout: `nue_touch_set_mouse_emulation` now drives SDL (`c7c97c8`), and `nue_init` leaves it off.
* Internal: `nue_backend_input` appended `touch_mouse_emulation` and `keyboard_count`; `nue_platform_ops` appended `keyboard_count` (platform layers add keyboards the backend cannot see and push
  `NUE_EVENT_KEYBOARD_ADDED/REMOVED` themselves; the core sums both counts). The Android layer wires it (nue-android); real Bluetooth/USB-OTG hotplug and the virtual-device filter on OEM ROMs need a device to verify.

## 0.1.4 (additive; core, approved by the user for the 64-bit guest memory model)

* New header `include/nue/vm.h` (included by `nue.h`): `nue_vm_get_info`, `nue_vm_reserve` (size, power-of-two alignment such as 4 GiB, placement hint or `NUE_VM_RESERVE_EXACT`),
  `nue_vm_region_get_info`, `nue_vm_commit`, `nue_vm_protect`, `nue_vm_decommit`, `nue_vm_release`; structs `nue_vm_info`, `nue_vm_reserve_desc`, `nue_vm_region_info`; flags `NUE_VM_READ/WRITE/EXEC`,
  `NUE_VM_CAN_ALIGN/CAN_EXEC`. Windows: `VirtualAlloc2` (alignment requirement) with a probe-and-re-reserve fallback; POSIX: `mmap(PROT_NONE)` trimmed to the alignment. Regions are owned by
  the caller (not released by `nue_shutdown`); the service works without `nue_init`. EXEC is refused with `NUE_ERR_UNSUPPORTED` on iOS. Offsets and sizes are in host pages.
* `include/nue_legacy/guest_memory.hpp` (legacy-side C++, not part of the C ABI): `nue::legacy::GuestMemory`, `ArenaMemory`, `IdentityMemory`; `guest_cpu.hpp`: abstract `GuestCpu`. See `GUEST_MEMORY.md`.

## 0.1.3 (additive; gfx session)

* `gfx.h`: MANAGED mode is real with `-DNUE_WITH_GFX=ON` (`nue_gfx_create` initialises bgfx). New: `nue_gfx_desc.native_window` (adopt a window the caller owns), `.max_draw_calls`;
  `nue_gfx_native.platform_ndt/platform_nwh/generation`; `nue_gfx_caps.vendor_id/device_id/max_*_handles`; `nue_gfx_state` + `nue_gfx_get_state` (the `TestCooperativeLevel` answer),
  `nue_gfx_reset_device`, `nue_gfx_apply_pending`, `nue_gfx_report_device_lost`, `nue_gfx_get_shader_cache_dir`, `nue_gfx_request_capture` + `nue_gfx_capture_fn`, GPU memory
  (`nue_gfx_memory_request/report`, `nue_gfx_add/remove_evictor`, `nue_gfx_evict_fn`), `nue_gfx_get_tex_caps`, notification `NUE_GFX_NOTIFY_DEVICE_RESET`. Thread rules rewritten in the header
  (render thread = the thread that created the context; other threads only record changes). Behaviour: `nue_gfx_get_gpu_caps` merges the live renderer's caps (returns `NUE_OK`, was
  always `NUE_OK_PARTIAL`) except for NOOP contexts; the null backend's invented window handles are refused by real renderers. See `GFX.md`, requests in `REQUESTS_gfx.md`.

## assets module (include/nue/assets.h, own version NUE_ASSETS_API_VERSION)

* 3: `nue_asset_container_write_range`, `nue_asset_sink_discards` / `nue_asset_sink_skip`, `nue_pack_entry_find_by_content`, `nue_pack_entry_sibling`, `nue_pack_catalog_*`,
  `NUE_PACK_BUILD_VERSION_1_0`; `.nuepack` version 1.1 (tree entries carry the original file offset; 1.0 packs still read). Additive only.
* 2: texture pack / mesh / model export layer. New: mesh resources (`NUE_ASSET_RES_MESH`, `nue_asset_mesh`, `nue_asset_resource_get_mesh`, `nue_asset_format.get_mesh` appended at the end of the
  struct), `nue_asset_export_model` (glTF / OBJ), the HUFF codec (`nue_huff_*`), `NUE_ASSET_RESFLAG_READONLY`, `nue_pack_variant_for_caps`, `nue_pack_mount_create_for_caps`,
  `nue_pack_mount_create_container`. Additive only; `tests/abi/reference/{ptr64,ptr32}.txt` refreshed.
* 1: first version (containers, JDLZ, NFS plugin, `.nuepack`, mounts).

## Texture module `NUE_TEX_API_VERSION` 1 -> 2 (additive; the module has its own counter, `texture.h`)

* New functions: `nue_tex_cook_image` (+ `nue_tex_cook_result`), `nue_tex_importer_set_classes`, `nue_tex_context_get_runtime_stats` (+ `nue_tex_runtime_stats`), `nue_tex_profile_get` / `_reset` / `_encode` (+ `nue_tex_profile`).
* `nue_tex_context_desc` gained `flags` (taken from `reserved`, the struct size is unchanged); `NUE_TEX_CONTEXT_ALLOW_RUNTIME_ENCODE` is the only flag. Without it a context never encodes at run time (cold conversion rule, `docs/TEXTURE.md` 2b).
* `NUE_TEX_CODEC_VERSION` 1 -> 2: cache keys and the level index use a fast 128-bit content hash instead of SHA-256. Old cache entries are ignored (never wrong, only unused): re-cook once.
* Behaviour: sRGB ASTC variants are cooked only when the request carries `NUE_TEX_REQ_SRGB`; the cache folder keeps a persisted `index.nuei` (rebuilt by a scan when absent or damaged).
* No removed or changed entry.

## 0.1.2 (additive)

* `gfx.h`: `NUE_FMTSUP_EMULATED` (driver decompresses at upload; requested by nue-texture).
* `mixer.h`: `nue_voice_ring_set_notifications` + `nue_ring_notify_fn` (DirectSound-style notification positions on ring voices, fired outside the mixer lock); listener space is documented as left-handed (+x right, +y up, +z forward); the [audio] functions take a short mutex, they are not lock-free.
* New headers `include/nuepp/{core,window,audio,storage}.hpp` (C++ wrapper over the C API).
* Fixes visible to platform layers: the VFS directory cache no longer depends on `nue_time_ns()`; tests use `GENERIC_EQ` so they stay valid on real platform layers.

## 0.1.1 (additive; consumers compiled against 0.1.0 keep working)

Public C API
* `memory.h` (new): `nue_memory_get_info`, budgets with policies, eviction hooks, pressure helpers; events `NUE_EVENT_MEMORY_PRESSURE`, `NUE_EVENT_SYSTEM_SUSPENDING`, `NUE_EVENT_SYSTEM_RESUMED`.
* `app.h`: events `NUE_EVENT_AUDIO_INTERRUPTED`, `NUE_EVENT_AUDIO_RESUMED`, `NUE_EVENT_AUDIO_ROUTE_CHANGED`; `nue_event_memory` payload.
* `system.h`: `nue_system_info.platform_flags/platform_variant/runtime_name` (appended), `nue_platform_flags`, `nue_system_get_platform_flags`.
* `power.h`: `nue_power_info.tdp_watts_current/min/max`, `suspend_supported`; `nue_power_request.tdp_watts`; `NUE_POWER_APPLIED_TDP` (all appended).
* `input.h`: `NUE_GLYPHS_STEAM`, `nue_input_set_glyph_override`, `nue_text_input_show_screen_keyboard`.
* `window.h`: `nue_display_info.min/max_refresh_hz/variable_refresh` (appended); `nue_window_request_refresh_rate`, `nue_window_set_frame_limit`, `nue_window_get_frame_limit`.
* `core.h`: `nue_frame_limiter_wait/reset`, `nue_timer_*`.
* `gfx.h`: `nue_gpu_caps`, `nue_format_family`, `nue_format_support`, `nue_gpu_probe`, `nue_gfx_get_gpu_caps`, `nue_format_family_name`.
* `null_backend.h`: `nue_null_set_memory`, `nue_null_signal_memory_pressure`, `nue_null_system_suspend`, `nue_null_audio_interruption`.
* `nue.h` includes `nue/texture.h` when it is installed.

Internal contracts (platform sessions)
* `platform_ops.h`: appended `pre_init`, `owns_lifecycle`, `memory_info_ex`, `gpu_probe`, `window_request_refresh`, `screen_keyboard` (guarded by `struct_size`).
* `backend.h`: `nue_backend_init.platform_owns_lifecycle`.
* Init order changed: platform `pre_init` -> storage roots -> settings load -> backend -> platform `init` (so `config_get_*` works inside platform init).
* CMake: libraries linked PUBLIC to `nue_platform_obj` / `nue_texture_obj` are forwarded to `nue`; `nue_texture_obj` and `src/legacy` hooks; OBJC/OBJCXX enabled on Apple.

## 0.1.0 follow-ups (core block 1, additive, internal interfaces)

* `src/core/internal/backend.h`: `nue_window_snapshot` gained `nue_bool relative_mouse` (set it when relative mouse mode is active).
* Backends should call `nue_internal_window_changed()` (or push through the null-backend pattern: update the snapshot before announcing the event) so that
  `nue_window_get_*` is never older than the events that announce a change.
* `include/nue/app.h`: the engine loop also runs inside the OS entry point on mobile (SDL_main); no special mobile call path. `nue_app_run` keeps the loop alive in the background.
* Public C ABI: no change.

## audio 1 (new API group `audio`, additive)

* New headers `include/nue/audio_codec.h`, `audio_dsp.h`, `audio_spatial.h` (library `nue::audio`, not included by `nue.h`), group version `NUE_AUDIO_API_VERSION 1`. Nothing in the core headers changed.
* `tools/abi/gen_abi_probe.py`: the three headers map to the `audio` group (one-line change to `GROUPS`, requested in `docs/REQUESTS_audio.md`). References refreshed for `ptr64` and `ptr32`.

## audio 2 (additive)

* `audio_codec.h`: `nue_adpcm_ea_xas_v0_decode_frame` (EA XAS v0, the 0x13-byte "Ginsu" frames), `nue_adpcm_ea_xa_decode_frame_ex` (EA-XA ADPCM frame or 61-byte 0xEE PCM frame), `NUE_ACODEC_EA_XAS_V0`, `NUE_EA_XAS_V0_*` and `NUE_EA_XA_PCM_FRAME_BYTES`. `NUE_ACODEC_EA_XA` streams now accept the mixed frame grammar. `NUE_AUDIO_API_VERSION` is 2.


## audio 3 (additive)

* New header `audio_perf.h`: performance mode (`nue_perf_*`: calibration, tier choice by CPU and memory, automatic governor). `audio_dsp.h`: `nue_dsp_quality`, `nue_*_set_quality`, `nue_reverb_create_q`, `nue_*_memory_bytes`, `nue_resampler_set_quality`. `audio_spatial.h`: `nue_spatial_set_quality`.
* New header `audio_fx.h`: time stretch / pitch (`nue_stretch_*`), engine sound (`nue_engine_synth_*`, `nue_engine_sweep_*`), haptics from audio (`nue_haptics_*`), latency tracker (`nue_latency_*`). `NUE_AUDIO_API_VERSION` is 4 (3 was the performance mode; every additive change of the group needs a higher number).


## audio 5 (additive)

* `audio_codec.h`: `NUE_ACODEC_MP3` (decoder through the streaming API), the LC3 codec (`nue_lc3_*`, Bluetooth LE Audio). `NUE_AUDIO_API_VERSION` is 5.


## audio 6 (additive)

* `audio_spatial.h`: SOFA (AES69) HRTF loading: `nue_hrtf_set`, `nue_hrtf_load_sofa`, `nue_hrtf_free`, `nue_spatial_set_hrtf_sofa`. `NUE_AUDIO_API_VERSION` is 6.

## audio 7 (additive)

* `audio_dsp.h`: the 113 EFX / EAX reverb presets: `NUE_EFX_PRESET_COUNT`, `nue_efx_preset_name`, `nue_efx_preset`, `nue_efx_preset_by_name`. `NUE_AUDIO_API_VERSION` is 7.

## audio 8 (additive)

* `audio_codec.h`: Xbox 360 XMA. Frame functions `nue_xma_*` (packet header, frame length, decoder handle, f32 and s16 output, tail), `NUE_ACODEC_XMA1`, `NUE_ACODEC_XMA2` for `nue_adec`
  (WAV files with format 0x0165, 0x0166 or an `XMA2` chunk, and raw descriptions). `NUE_AUDIO_API_VERSION` is 8.
* `legacy_x360`: new library `nue::legacy_x360_xma` with `nue_legacy/x360/xma_unit.hpp`, the console's XMA unit. C++, not part of the native ABI.

## audio 9 (additive)

* `audio_codec.h`: `NUE_ACODEC_WMA1`, `NUE_ACODEC_WMA2`: Windows Media Audio 1 and 2 in ASF files (`.wma`) for `nue_adec`. No new functions. `NUE_AUDIO_API_VERSION` is 9.
