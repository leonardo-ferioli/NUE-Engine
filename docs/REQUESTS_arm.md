# Requests from the ARM team (Switch, Nintendo 3DS, Nintendo DS, Game Boy Advance)

What the modules under `src/legacy/arm/consoles.cmake` would like from others. None of it stops them: each entry says what they do meanwhile.

## To the owners of shared legacy modules

1. **`spirv_kit`, `host_sockets`, `host_sound`, `host_video`** (PowerPC team): the shader translators of the Switch and the Nintendo 3DS, their network modules, the sound of every title and the
   films of the Switch stand on them. This branch contains the PowerPC branch up to `23aa015` for that reason: the headers, without what is behind them. The four folders are taken over
   unchanged from that branch when they are finished there. It would help if they were declared in files of their own (`src/legacy/<module>/consoles.cmake`) instead of the PowerPC one.
   `host_video::Codec` has H.264, MPEG-2 and DivX; the Switch's films are mostly VP9, and VP8 and H.265 exist: meanwhile `add_movie` takes a decoder for those from the port.
2. **`src/legacy/d3d11x`**: `Gpu` (Level B) is the renderer of `switch/gfx`, `n3ds/gfx` and `lcd`. Wanted, in this order, for NVN (research on what `bgfx::nue::d3d` has, interface version 3):
   tessellation stages; the last vertex as the provoking one; a second stencil reference and a second pair of stencil masks, one per face; depth bounds; ASTC in the block sizes other than 4x4, 6x6 and
   8x8; logic operations of the output merger (Nintendo 3DS too); conditional draws on two counters in memory; buffers by 64-bit address in a shader; importing memory of the program; transform
   feedback. Meanwhile: what can be done in a shader or on the processor is done there, and the rest is named in the log once.

## To core

3. **Which pages were written since I last asked** (`nue/vm.h`): `MEM_WRITE_WATCH` on Windows, write protection faults or `userfaultfd` elsewhere. The Switch's GPU reads the title's own memory, and
   titles do not say what they changed. Meanwhile: checksums of what a draw uses, as Direct3D 11.X does.
4. **One page at two addresses** (`nue/vm.h`; the Xbox 360 page lists the same). Meanwhile: page tables in the bridges of Game Boy Advance and Nintendo DS; `svcControlMemory` MAP of the
   Nintendo 3DS fails with a line in the log.
5. **Host fibers** as a service: `src/legacy/xone/kernel/fiber_switch`, `src/legacy/ppc/runtime/fiber` and `src/legacy/arm/run/common/fiber` began as the same file. The last one is the one to
   take: outside Windows it also keeps for each fiber which C++ exceptions it is handling (without that, two fibers that switch inside a `catch` take each other's), it tells the address and thread
   sanitizers about each switch, and its tests run under both.

## To audio

6. **Decode one Opus packet** (`nue/audio_codec.h`): 48, 24, 16, 12 and 8 kHz, one or two channels, multistream; libopus is inside the module already. For `hwopus` of the Switch. Meanwhile
   `add_audio` takes a decoder from the port.
7. **AAC** (ADTS frames, low complexity) for titles of the Nintendo 3DS: see the question in `THIRD_PARTY_N3DS.md`.

## To texture

8. The Z-ordered tiles of 8 x 8 of the PICA200 and the block linear layout of the Tegra X1 are decoded inside `n3ds/gfx` and `switch/gfx`. If other consoles need them, they could move.

## To gfx

9. A film decoder (VP9 first, then H.264) for the Switch: until there is one its films are black pictures with their sound, unless the port brings a decoder.
