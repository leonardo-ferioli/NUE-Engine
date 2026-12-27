# Requests from the MIPS team to other areas

The modules are described in [src/legacy/mips/README.md](../src/legacy/mips/README.md). None of these stops work: each says what is done meanwhile.

## To core

### C1. One range of memory at two addresses (`nue/vm.h`)

Every console of this family sees its RAM at several addresses, and programs use them: PlayStation and Nintendo 64 at three, PlayStation 2 at five, PSP at two that games mix all the time (display lists and frame buffers with
bit 30 set). Xbox 360 lists the same gap for its physical memory views ([LEGACY_X360.md](LEGACY_X360.md), "Missing"). What is asked for: map `bytes` of a reserved region a second time at another offset of it
(`MapViewOfFile3` with placeholders on Windows, a shared memory object mapped twice elsewhere), with one commit for both. Where the host cannot, an error, and the caller folds as today.

Meanwhile: `Memory::fold` in each access (one AND). With aliases it becomes the identity.

### C2. Shared places for what several teams need

- `load_be` / `store_be` are in `x360/guest.hpp`. The MIPS family has its own (`mips/endian.hpp`); the PowerPC team needs them for four consoles. A header beside `guest_memory.hpp` would serve all.
- The fiber switch is now in `src/legacy/xone/kernel` and, adapted, in `src/legacy/mips/runtime/strand.cpp`. A module of the core or of `libnue_legacy` could hold it.
- `PARAM.SFO` is the same format on PSP, PlayStation 3 and PlayStation 4. The PSP's reader is in `include/nue_legacy/psp/loader/prx.hpp`.

### C3. `LICENSING.md` and `docs/AGENT_GUIDE.md`

The list of registers in `LICENSING.md` needs [THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md), [_PS1](THIRD_PARTY_PS1.md), [_PS2](THIRD_PARTY_PS2.md), [_PSP](THIRD_PARTY_PSP.md) and [_N64](THIRD_PARTY_N64.md).

## To whoever joins the branches

### J1. `host_sound` and `host_sockets` exist twice

The PowerPC branch (`claude/legacy-consoles-ppc`) has the modules `src/legacy/host_sound` and `src/legacy/host_sockets`, which name no console. The MIPS consoles need the same two things four and three times over, so this
branch has them too, with the **same public headers and contract tests, byte for byte** (taken from `23aa015`), the same targets (`nue_legacy_host_sound`, `nue_legacy_host_sockets`) and the same options. When the branches meet:
keep one implementation (each README says where the code came from), and declare the two modules once: `nue_legacy_require()` of this branch skips a target that exists, `nue_ppc_add_modules()` does not.

### J2. The PowerPC branch's `atrac` and `host_video` finish the PSP

`psp/audio` and `psp/media` take their decoders through interfaces with the same functions as `nue_legacy/atrac/atrac.hpp` (`Decoder::decode`, `reset`) and `nue_legacy/host_video/decoder.hpp`. In one tree, an adapter of a few
lines in the port, or in `include/nue_legacy/psp/console.hpp`, gives the PSP its music.

### J3. `raster` and `disc` name no console

`src/legacy/raster` (pixel programs, a null device, a CPU device, NUE's bgfx) and `src/legacy/disc` (images, ISO 9660) are for whoever has a fixed-function chip or a disc: Dreamcast, Saturn, Game Boy. Another family asks for
them with `nue_legacy_require(raster)` after including `src/legacy/mips/cmake/NueLegacyModules.cmake`.

## To CI (`.github/workflows/ci.yml`)

### I1. The Xbox 360 job builds one test program less than it runs

On the base of the console branches the jobs `windows-x64-x360` and `linux-x64-x360` fail: the step "Build" names `nue_test_legacy_x360` and not `nue_test_legacy_x360_fast`, whose five tests are then "Not Run". Add the target to
that step. (Run 52013725824.) It fails on every branch that starts from there, this one included.

## To audio

Formats that games of these consoles use and NUE's audio module does not decode. The consoles' modules work without them and say which sound is missing.

| Format | For | Note |
|---|---|---|
| ATRAC3, ATRAC3plus | the music of almost every PSP game; PlayStation 3 too | the only open decoders are FFmpeg's (LGPL): as with XMA, an own decoder with FFmpeg's number tables on the register |
| AAC (LC) | PSP `sceAac` | few games |
| MPEG audio layer 2 | PlayStation 2 films | minimp3, which the module carries, decodes it; the codec table of [AUDIO.md](AUDIO.md) does not offer it |

CD-XA ADPCM and the SPU's reverb and interpolation are in the consoles' own modules.

## To whoever takes video

NUE has no video decoder. H.264 (PSP films, 480 x 272, Main profile; PlayStation 3 and 4 later) and MPEG-2 (PlayStation 2 films decode most of it on the console's own IPU, which `ps2/system` has). Candidates without FFmpeg, not
evaluated: edge264 (BSD-3-Clause), OpenH264 (BSD-2-Clause). The PSP's module takes a decoder through an interface and skips films without one.

## To gfx

### G1. What the shared renderer needs of bgfx (`src/legacy/raster/bgfx`)

To be checked when its device is written, and asked for here with the case that failed: reading a render target back at any time and waiting for it; the colour of the target inside a pixel program (`Caps::read_target`), or a
cheap copy of a rectangle of it; exact texel fetch on every renderer; a blend constant for each draw; 16-bit `rgb5a1` render targets with red in the low bits.
