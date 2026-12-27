# Requests from the team of the SuperH and 8-bit consoles to other areas

Dreamcast, Saturn, Game Boy, Game Boy Color. The modules are described in [src/legacy/sh/README.md](../src/legacy/sh/README.md) and [src/legacy/sm83/README.md](../src/legacy/sm83/README.md). None of these stops work: each
says what is done meanwhile.

## To whoever joins the branches

### J1. The modules that name no console

`raster`, `disc`, `host_sound` and `host_sockets` are declared by `src/legacy/mips/consoles.cmake` and implemented on that branch; this branch merged it at `3747c64`, when `disc`, `host_sound`, `host_sockets` and the software
device of `raster` were headers. Merge that branch again before judging a test that needs them. `src/legacy/chd` and `src/legacy/m68k` name no console either, and the other consoles with discs can use the first.

### J2. `machine` and the clock of the MIPS consoles

`src/legacy/machine` (guest time, devices, the bus, byte order, the fatal stop) and the same classes in `include/nue_legacy/mips` (`clock.hpp`, `device.hpp`, `bus.hpp`, `endian.hpp`, `fatal`) do one job. The differences: here the time is a
field of the running processor's context, so that two processors can take turns; there a device can have registers of 128 bits. One module for both families would be better than two. It needs a decision of the MIPS team, whose
packages build on theirs.

### J3. toml++ in one place

`src/legacy/x360/third_party`, `src/legacy/mips/third_party` and other families have a copy each. This family reads the MIPS one (`src/legacy/machine/cmake/NueToml.cmake`). A common folder, `src/legacy/third_party/tomlplusplus`, with
one row in one register would serve all.

### J4. `NueLegacyModules.cmake` in a neutral place

The functions that declare a module name nothing of MIPS and live in `src/legacy/mips/cmake`. Two families use them.

## To core

### C1. `LICENSING.md` and `docs/AGENT_GUIDE.md`

The list of registers in `LICENSING.md` needs [THIRD_PARTY_SH.md](THIRD_PARTY_SH.md), [_SM83](THIRD_PARTY_SM83.md), [_DREAMCAST](THIRD_PARTY_DREAMCAST.md), [_SATURN](THIRD_PARTY_SATURN.md), [_GB](THIRD_PARTY_GB.md) and
[_GBC](THIRD_PARTY_GBC.md).

## To the owners of `raster` (the MIPS team) and to gfx

### R1. Translucent polygons in the order of each pixel

The Dreamcast's chip sorts translucent polygons for every pixel. The renderer's `Device` draws in the order it is given, so the layer sorts triangles, which is wrong where they cross. What would be right: a pixel program
that appends its colour and depth to a list, and a pass that sorts and blends the lists (Deecy's shaders, MIT, do it in WebGPU). `<bgfx/nue_d3d.h>` has storage views in pixel shaders on Vulkan. Asked for: `Caps::pixel_lists`, and a
way to draw with them.

### R2. `rgb565`, `rgba4` and `argb1555` as texture formats

The Dreamcast's textures and frame buffers are in these. Meanwhile the layer converts to `rgba8`.

## To audio

### A1. Yamaha's 4-bit ADPCM

The sound chip of the Dreamcast plays it, and decodes it in its own module. If another console wants it (`nue_adpcm_yamaha_*`), it is in `src/legacy/dreamcast/audio`.

## To team arm

### M1. The Dreamcast's sound processor

An ARM7DI that runs a driver of the game: 32-bit instructions only, a flat image at address 0, interrupts on FIQ, and a memory that is not an arena. `src/legacy/dreamcast/arm7` translates it word by word with a small core of its own. If the
ARM family's recompiler takes flat ARMv3 images with a run-time target that needs no handheld, it can take its place.
