<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/nue-logo-dark.png">
    <img alt="NUE Engine logo" src="assets/nue-logo-light.png" width="420">
  </picture>
</p>

<h1 align="center">NUE Engine</h1>

<h3 align="center">Every game is becoming native software.<br>NUE is the runtime underneath.</h3>

<p align="center">
  Code from any console, running native on Windows, Linux, Steam Deck, Android, iOS and macOS.
</p>

<p align="center">
  <b>English</b> &middot;
  <a href="docs/i18n/README.es.md">Español</a> &middot;
  <a href="docs/i18n/README.pt-BR.md">Português</a> &middot;
  <a href="docs/i18n/README.zh.md">简体中文</a> &middot;
  <a href="docs/i18n/README.ja.md">日本語</a>
</p>

<p align="center">
  <a href="#what-is-nue-engine">What it is</a> &middot;
  <a href="#any-console-in">Consoles</a> &middot;
  <a href="#every-device-out">Devices</a> &middot;
  <a href="#what-does-nue-give-a-game">The runtime</a> &middot;
  <a href="#upscaling-and-frame-generation">Upscaling</a> &middot;
  <a href="#how-is-a-console-layer-written">Layers</a> &middot;
  <a href="#build">Build</a> &middot;
  <a href="#faq">FAQ</a> &middot;
  <a href="#documentation">Documentation</a>
</p>

<p align="center">
  <img alt="Runs on Windows, Linux, Steam Deck, Android, iOS and macOS" src="assets/badge-runs-on.svg" height="28">
  <img alt="C API with a C++ wrapper" src="assets/badge-api.svg" height="28">
  <img alt="Built on SDL3 and bgfx" src="assets/badge-base.svg" height="28">
  <img alt="Licence: AGPL-3.0 or commercial" src="assets/badge-licence.svg" height="28">
</p>

<p align="center">
  <img alt="Any console in, every device out: games from Xbox, PlayStation, Nintendo, Sega and Windows pass through NUE Engine and run native on Windows, Linux, Steam Deck, Android, iOS and macOS" src="assets/hero.svg" width="860">
</p>

## What is NUE Engine?

**NUE Engine is the runtime that statically recompiled games run on.**

Static recompilation turns the machine code of a console game into source code that builds for any device. What it leaves behind
is the machine itself: its system, its graphics, its sound, its controllers and its memory. NUE is that machine, written once.

A recompiled game links against NUE and becomes a native program. No emulator sits in between, and the original hardware is not
needed.

<p align="center">
  <img alt="From a console game to a native game: the static recompiler turns the game's machine code into C or C++, which is linked against NUE" src="assets/pipeline.svg" width="860">
</p>

## Any console in

NUE is built for every machine games were written for. Each one gets a single legacy layer that answers the calls its games make:
its graphics API, its audio hardware, its system and its memory map. Everything under that layer is shared, so a new console costs
one layer.

| Maker | Machines |
|---|---|
| Microsoft | Windows (Direct3D 9, Win32, DirectSound, DirectInput), Xbox, Xbox 360, Xbox One |
| Sony | PlayStation, PlayStation 2, PlayStation 3, PlayStation 4, PSP |
| Nintendo | Nintendo 64, GameCube, Wii, Wii U, Switch, Game Boy, Game Boy Color, Game Boy Advance, Nintendo DS, Nintendo 3DS |
| Sega | Saturn, Dreamcast |

<p align="center">
  <img alt="The legacy layer changes with the console a game came from while the native ABI and the platform layers stay the same" src="assets/legacy-layers.svg" width="860">
</p>

What a layer is made of is in [Writing a legacy layer](docs/LEGACY_LAYERS.md). The order of work is in the [roadmap](docs/ROADMAP.md).

## Every device out

The game's code is compiled for the device, and NUE meets it there with what that system really offers: Windows, Linux, SteamOS on
the Steam Deck, Android, iOS and macOS, on x86-64 and arm64. A phone gets its thermal and frame pacing services, a Steam Deck gets
gamescope and GameMode, a PC gets its own audio and display stack. The game sees one API everywhere.

<p align="center">
  <img alt="Native services NUE uses on Windows, Linux and SteamOS, Android, iOS and macOS" src="assets/native-systems.svg" width="860">
</p>

## What does NUE give a game?

A console is a processor, a graphics chip, a sound chip, controllers and a system. A recompiled game still expects every one of
them. NUE puts the device's own in their place.

<p align="center">
  <img alt="The NUE Engine stack: the recompiled game on top of one legacy layer per console, the native ABI and the platform layers" src="assets/runtime-stack.svg" width="860">
</p>

| The console had | NUE gives the game |
|---|---|
| **A processor.** PowerPC, x86, MIPS, ARM, SuperH, the 8-bit chip of the Game Boy. | Its code recompiled for the device, inside the memory it expects: 32-bit, big-endian, the console's own map. |
| **A graphics chip.** Direct3D on Windows and every Xbox. The GPU, GS, RSX, GE and GNM of PlayStation. The RDP, GX, GX2 and NVN of Nintendo and the chips of its handhelds. The VDP and PowerVR of Sega. | One renderer on Vulkan, Direct3D 12, Direct3D 11, Metal and OpenGL ES. The game's draw calls and shaders are translated and its textures transcoded for the GPU in the device. |
| **A sound chip.** DirectSound and XAudio, XMA, the SPU of PlayStation, the DSP of GameCube and Wii, the channels of the Game Boy, SCSP and AICA. | One mixer with 3D sound, HRTF and reverb, and a decoder for each format games shipped: XMA, WMA, the ADPCM of PlayStation, GameCube, Xbox and EA, Vorbis, Opus, FLAC and MP3. |
| **Controllers.** | Any gamepad, keyboard, mouse or touch screen, with the button glyphs of the pad in your hands. |
| **A system.** A kernel, a disc, a memory card. | Files, saves, threads, clocks, power and lifecycle, the same on every device. |
| **A fixed screen.** | Any resolution and refresh rate, upscaled with FSR 1, FSR 2, FidelityFX CAS, NVIDIA Image Scaling, Snapdragon GSR or Arm ASR. |

New games and tools reach the same runtime directly, through a stable C API with a C++ wrapper. NUE comes with its tools (`nue_pack`,
`nue_texconv`, `nue_audio`, `nue_x360_recomp`, `nue_replay`) and installs as an SDK that a project finds with `find_package(nue)`.

This is how one call travels through it:

<p align="center">
  <img alt="A Direct3D 9 call travelling from the recompiled game through the legacy ABI, the native ABI and the platform layer to the GPU" src="assets/flow.svg" width="860">
</p>

## Upscaling and frame generation

A game on NUE draws at one size and is shown at another. The upscaler fills the screen, the frame generator fills the time between
two frames, and both sit behind one API and one switch in the game's menu. NUE asks the device what it can run and picks the
strongest one.

<p align="center">
  <img alt="One upscaling and frame generation API in front of AMD FSR, NVIDIA DLSS and RTX Remix, Intel XeSS, Qualcomm Snapdragon GSR, Arm ASR and Apple MetalFX" src="assets/upscaling.svg" width="860">
</p>

| From | Upscaling | Frame generation and beyond |
|---|---|---|
| NUE | Bilinear, bicubic and Lanczos | |
| AMD | FidelityFX CAS, FSR 1, FSR 2, FSR 3, FSR 3.1, FSR 4 and FSR Redstone | FSR Frame Generation, FSR Ray Regeneration, FSR Radiance Caching and Anti-Lag 2 |
| NVIDIA | NVIDIA Image Scaling, DLSS 1, DLSS 2, DLAA, DLSS 4 and DLSS 4.5 | DLSS 3 Frame Generation, DLSS 3.5 Ray Reconstruction, DLSS 4 Multi Frame Generation, DLSS 4.5 Dynamic Multi Frame Generation, DLSS 5, Reflex 2 and RTX Remix |
| Intel | XeSS 1, XeSS 2 and XeSS 3 | XeSS Frame Generation, XeSS 3 Multi-Frame Generation and Xe Low Latency |
| Qualcomm | Snapdragon GSR 1, Snapdragon GSR 2 and Adreno Neural Fusion | |
| Arm | Accuracy Super Resolution | |
| Apple | MetalFX spatial and temporal | MetalFX frame interpolation |

Every one of them takes the same quality modes, from native resolution with anti-aliasing down to a third of the output, and frame
generation at 2x, 3x and 4x. The game never talks to a vendor SDK: it gives NUE the frame, and depth and motion when it has them.

**RTX Remix.** Remix rebuilds a classic game with path tracing from its Direct3D 9 draw calls. NUE's Direct3D 9 layer holds exactly
what Remix works from, every draw, texture, light and camera of the game, which makes a recompiled Direct3D 9 game a Remix target.

Details are in [Upscaling](docs/UPSCALING.md).

## How is a console layer written?

A layer is only as faithful as what it knows about the games that call it. NUE is built around a loop that finds that out fast:
record the calls a game makes, keep them in a versioned trace, replay them with no game running, and compare the result with the
original platform. A difference goes back to the start of the loop.

<p align="center">
  <img alt="The reverse engineering loop: record, trace, replay, compare, and a difference goes back to the start" src="assets/reverse-engineering.svg" width="860">
</p>

The tools and the workflow are in [Reverse engineering with NUE](docs/REVERSE_ENGINEERING.md).

## Build

```
git clone https://github.com/leonardo-ferioli/NUE-Engine.git
cd NUE-Engine
git submodule update --init --depth 1 third_party/SDL
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

Presets: `windows-x64`, `windows-x86`, `linux-x64`, `android-arm64`, `ios-arm64` and `host-debug`. The presets ending in `-gfx`
(`windows-x64-gfx`, `android-arm64-gfx`, `ios-arm64-gfx`) add graphics:

```
git submodule update --init --depth 1 third_party/nue_bgfx
cmake --preset windows-x64-gfx
cmake --build --preset windows-x64-gfx
```

| Option | What it adds |
|---|---|
| `NUE_WITH_GFX` | The graphics module and the upscalers |
| `NUE_WITH_LEGACY_D3D9` | The Direct3D 9 layer, and `d3d9.dll` on Windows |
| `NUE_WITH_LEGACY_DSOUND` | The DirectSound layer, and `dsound.dll` on Windows |
| `NUE_WITH_LEGACY_WIN32` | The Win32 subset and DirectInput layers |
| `NUE_WITH_LEGACY_X360` | The Xbox 360 recompiler and XMA unit |

The Android AAR and its sample app are built with Gradle from [`android/`](docs/PLATFORM_ANDROID.md). The iOS framework is built with
Xcode from [`ios/`](docs/PLATFORM_IOS.md).

## FAQ

### What is static recompilation?

Static recompilation translates a game's original machine code (PowerPC, x86, MIPS, ARM) into C or C++ source ahead of time. That
source is compiled like any other program for the target device. The game's logic stays what its developers shipped, and only the
processor it runs on changes.

### Is NUE Engine an emulator?

No. An emulator recreates a console in software and runs the original code inside it. NUE is linked into a game that has already
been recompiled, so what you launch is the game itself.

| | Emulator | Recompiled game on NUE |
|---|---|---|
| The game's code | Translated while the game runs | Translated once, ahead of time, and compiled for the device |
| What you launch | The emulator, which loads the game | The game, a native program |
| The console | Its hardware is modelled in software | Its APIs are answered by native code |
| Code generation at run time | Usually a JIT | None, so it fits systems that forbid one, such as iOS |

### Which consoles does NUE Engine target?

Windows games (Direct3D 9, Win32, DirectSound, DirectInput), Xbox, Xbox 360, Xbox One, PlayStation 1 to 4, PSP, Nintendo 64,
GameCube, Wii, Wii U, Switch, the Game Boy family, Nintendo DS and 3DS, Sega Saturn and Dreamcast. Each one is a legacy layer on the
same runtime.

### Which devices does a game on NUE run on?

Windows, Linux, SteamOS on the Steam Deck, Android, iOS and macOS, on x86-64 and arm64 processors.

### How is NUE different from a recompiler such as XenonRecomp or N64Recomp?

A recompiler translates the game's code. NUE is what the translated code runs on: the graphics, audio, input, storage and system
services the game expects from its console. NUE also carries its own Xbox 360 recompiler, which starts from ReXenon, a fork of
XenonRecomp.

### How is NUE different from Wine, Proton or DXVK?

Those answer Windows calls for an unmodified Windows program, which still needs a processor that runs its original code. NUE is
linked into recompiled code, so the result is a native program for the device, phones and ARM processors included. Like DXVK, NUE's
Direct3D 9 layer can also be dropped next to a Windows game as `d3d9.dll`.

### Can I use NUE for a new game or a tool?

Yes. The native C API, with its C++ wrapper, gives a program the window, input, audio, storage, graphics and power services directly.
A native program links no legacy code.

### Does NUE Engine include games, firmware or SDK code?

No. NUE contains no game data, no console firmware and no code taken from a console SDK. A recompilation project supplies its own
game files.

### Is NUE Engine open source?

Yes. NUE Engine is released under the GNU Affero General Public License, version 3 (AGPL-3.0). A studio that ships a closed-source game
on NUE takes the commercial licence instead. Both are described in [LICENSING.md](LICENSING.md).

### Where can I see what runs today?

[docs/STATUS.md](docs/STATUS.md) lists every module, layer and platform with what is tested.

## Documentation

Start here:

- [Architecture](docs/ARCHITECTURE.md)
- [Native API](docs/API.md) and [API changes](docs/API_CHANGES.md)
- [The two ABIs](docs/ABI.md)
- [Roadmap](docs/ROADMAP.md)
- [Status](docs/STATUS.md)

Modules:

- [Graphics](docs/GFX.md), [NUE's own bgfx](docs/NUE_BGFX.md) and [the Direct3D 9 seam](docs/GFX_D3D9_SEAM.md)
- [Upscaling](docs/UPSCALING.md)
- [Audio](docs/AUDIO.md)
- [Textures](docs/TEXTURE.md)
- [Asset formats](docs/ASSET_FORMATS.md) and [the `.nuepack` format](docs/NUEPACK.md)

Legacy layers:

- [Writing a legacy layer](docs/LEGACY_LAYERS.md)
- [Reverse engineering with NUE](docs/REVERSE_ENGINEERING.md)
- [Guest memory](docs/GUEST_MEMORY.md)
- [Direct3D 9](src/legacy/d3d9/docs/D3D9_BGFX.md)
- [DirectSound](docs/LEGACY_DSOUND.md)
- [Win32 and DirectInput](docs/LEGACY_WIN32.md)
- [Xbox 360](docs/LEGACY_X360.md)

Platforms:

- [Windows](docs/PLATFORM_WINDOWS.md), [Linux and SteamOS](docs/PLATFORM_LINUX.md), [Android](docs/PLATFORM_ANDROID.md) and [iOS](docs/PLATFORM_IOS.md)
- [Porting a platform](docs/PORTING.md)

Working on NUE:

- [Contributing](CONTRIBUTING.md)
- [Working in the repository](docs/AGENT_GUIDE.md)

## Built on

- **Platform and graphics:** [SDL3](https://github.com/libsdl-org/SDL), [bgfx](https://github.com/bkaradzic/bgfx) and SPIRV-Cross.
- **Textures:** [astc-encoder](https://github.com/ARM-software/astc-encoder), [etcpak](https://github.com/wolfpld/etcpak),
  [bcdec](https://github.com/iOrange/bcdec) and [stb_image](https://github.com/nothings/stb).
- **Audio:** [Opus](https://github.com/xiph/opus), [dr_flac](https://github.com/mackron/dr_libs), [stb_vorbis](https://github.com/nothings/stb),
  [minimp3](https://github.com/lieff/minimp3), [libebur128](https://github.com/jiixyj/libebur128) and [libmysofa](https://github.com/hoene/libmysofa), among others.
- **Xbox 360:** the recompiler starts from [ReXenon](https://github.com/zer0ducksgiven/ReXenon), a fork of
  [XenonRecomp](https://github.com/hedge-dev/XenonRecomp).

Versions, licences and the rest of the third-party code are listed per module: [graphics](docs/THIRD_PARTY_GFX.md),
[upscaling](src/upscale/THIRD_PARTY_NOTICES.md), [audio](docs/THIRD_PARTY_AUDIO.md), [textures](docs/THIRD_PARTY_TEXTURE.md),
[assets](docs/THIRD_PARTY_ASSETS.md), [DirectSound](docs/THIRD_PARTY_DSOUND.md), [Win32](docs/THIRD_PARTY_WIN32.md) and
[Xbox 360](docs/THIRD_PARTY_X360.md).

## Licence

NUE Engine is open source under the [GNU Affero General Public License, version 3](LICENSE). A commercial licence is available for games
and products that are not released under the AGPL. [LICENSING.md](LICENSING.md) says which one applies to you.

Code from other projects keeps its own licence.
