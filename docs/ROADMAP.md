# Roadmap

Every game is becoming native software. This page is the order in which NUE gets there. What runs today is in [STATUS.md](STATUS.md).

## Where NUE is going

A recompiled game talks to the machine it was written for: a processor, a graphics chip, a sound chip, controllers and a system. NUE
answers with one **legacy layer** per machine, on top of one native runtime. The work ends when a game from any machine links against
NUE and runs as a native program on Windows, Linux, Steam Deck, Android, iOS and macOS.

```
 recompiled game (any machine)
        |
 legacy layer of that machine          <- the only part written again
        |
 native ABI                            <- shared by every layer
        |
 platform layers: Windows, Linux and SteamOS, Android, iOS, macOS
```

## The order

NUE takes the machines from the hard end. A modern console asks for the most: a whole operating system, a Direct3D 11 class GPU, an
audio processor of its own, online services. With that answered, every machine before it asks for less, and most of them share a
processor family with one that is already done.

| Step | Machines | Carries over | Written for it |
|---|---|---|---|
| 1 | Windows: Direct3D 9, Win32, DirectSound, DirectInput | Nothing. These are the first layers and the model for the rest | The shape of a layer, guest memory, the record and replay loop |
| 2 | Xbox 360 | The renderer, the mixer, guest memory | The PowerPC recompiler, XMA, the console's kernel and its graphics |
| 3 | Xbox One | The renderer, XMA | The x86-64 system layer, Direct3D 11.X, the audio processor, the console's services |
| 4 | PlayStation 4 | The x86-64 model, the Direct3D 11 class renderer and the audio path of Xbox One | Its kernel, GNM, its audio library |
| 5 | PlayStation 3, Wii U, Wii, GameCube | The PowerPC recompiler of Xbox 360 | The SPUs and RSX of PlayStation 3; GX and GX2 |
| 6 | Xbox | The Windows layers: x86, and Direct3D 8 next to Direct3D 9 | Its kernel |
| 7 | PlayStation, PlayStation 2, PSP, Nintendo 64 | One MIPS recompiler for the four | Their command streams: GPU, GS, GE and RDP |
| 8 | Switch, Nintendo 3DS, Nintendo DS, Game Boy Advance | One ARM recompiler for the four | NVN and the graphics chips of the handhelds |
| 9 | Dreamcast, Saturn, Game Boy, Game Boy Color | The command stream renderer of step 7 | SuperH and the 8-bit processor of the Game Boy |

A layer is written when a game needs it, and the first game through a layer is what shapes it. That is how Direct3D 9 was built and
how Xbox 360 and Xbox One are being built. [LEGACY_LAYERS.md](LEGACY_LAYERS.md) says what a layer is made of, and each layer has its
own page: [Direct3D 9](../src/legacy/d3d9/docs/D3D9_BGFX.md), [DirectSound](LEGACY_DSOUND.md), [Win32 and DirectInput](LEGACY_WIN32.md),
[Xbox 360](LEGACY_X360.md).

## What every layer leans on

Each machine uses the same shared parts, which is why a new one costs a layer and not an engine:

- **Recompilers.** One per processor family. PowerPC came with Xbox 360 and x86-64 comes with Xbox One; MIPS, ARM and SuperH arrive with
  their consoles.
- **Guest memory.** The address space the game expects: 32-bit pointers on a 64-bit host, big-endian data, fixed memory maps
  ([GUEST_MEMORY.md](GUEST_MEMORY.md)).
- **One renderer.** NUE's own bgfx, with Direct3D 11 style rendering on Vulkan for console titles ([NUE_BGFX.md](NUE_BGFX.md)). Older
  consoles feed a command stream to a processor instead of calling an API; their layer interprets that stream into the same renderer.
- **Texture formats.** Tiled, swizzled and palettised formats are decoded and transcoded in the texture module, next to BC, ETC, ASTC
  and PVRTC.
- **Audio.** Every console's formats and its sound hardware end in the one mixer.
- **Input and timing.** Controllers mapped to the native input module, and the refresh rates and frame pacing the game relied on.
- **Record and replay.** What a game calls is recorded, replayed with no game running and compared with the original platform
  ([REVERSE_ENGINEERING.md](REVERSE_ENGINEERING.md)). It becomes one trace format and one replay tool for every layer.

## The runtime's own road

- **macOS.** The sixth platform layer, next to iOS: Metal and MetalFX.
- **Real devices.** The engine's own tests on a Steam Deck, a Linux desktop, a phone and an iPhone, where today there are builds.
- **Frame generation.** The vendor runtimes behind `nue_upscale`: FSR 3 and FSR Redstone, DLSS up to DLSS 5 with Multi Frame
  Generation, XeSS 3, and the factors above 4x ([UPSCALING.md](UPSCALING.md)).
- **RTX Remix.** Path tracing for Direct3D 9 games, through the Direct3D 9 layer.
- **1.0.** The native ABI frozen ([ABI.md](ABI.md)).

## What NUE does not contain

NUE contains no game data, no console firmware and no code taken from a console SDK. A legacy layer is written from public
documentation and from observing a game, and a recompilation project supplies its own game files. The licence is in
[LICENSING.md](../LICENSING.md).
