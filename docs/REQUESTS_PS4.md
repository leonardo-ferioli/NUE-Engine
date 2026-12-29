# Requests of the PlayStation 4 modules to other areas

## To core (`include/nue/vm.h`): the same memory at two addresses (2026-12-26)

A title maps its physical memory where it likes, and may map a range twice. `nue_vm_*` cannot show the same pages at two addresses (docs/LEGACY_X360.md says so of the Xbox 360's mirrors,
and Wii U, Switch and PlayStation 2 have them too). What is asked:

    nue_vm_section_create(size, &section)                                 memory without an address (CreateFileMapping of the page file; memfd_create; ashmem or shm on phones)
    nue_vm_map_section(region, offset, section, section_offset, size, protection)        shown inside a reserved region (MapViewOfFile3 with a placeholder; mmap MAP_FIXED)
    nue_vm_unmap_section(region, offset, size)                            the address space stays reserved

Until then `src/legacy/ps4/bridge/memory` has it for itself (package `ps4-bridge-memory`), and moves here if this comes.

## To audio (`nue::audio`): ATRAC9 and AAC (2026-12-26)

`libSceAjm` and `libSceNgs2` decode ATRAC9; PS Vita and Switch middleware use it too. The decoder (LibAtrac9, MIT) is brought into `src/legacy/ps4/audio/third_party` behind
`codecs/codec.hpp`. It belongs next to the ADPCM, XMA and WMA decoders of `include/nue/audio_codec.h`; so does an AAC-LC decoder if one with a clear licence is found.

## To core or audio: a place for the H.264 decoder (2026-12-26)

Package `ps4-media-h264` brings one (libavc, Apache-2.0) into `src/legacy/ps4/system/media/h264` behind `VideoDecoder` of `nue_legacy/ps4/system/media.hpp`. The movies of PlayStation 3, PSP,
Wii U, Switch, Nintendo 3DS and Xbox One are H.264 too: it knows nothing of PlayStation 4 and belongs in a module of its own that all of them can use.

## To core: the time of a file that wavers (2026-12-29)

`nue_stat::modified_unix_ms` comes from the present moment of two clocks (`file_time_to_unix_ms` in `src/core/os_util.cpp`), read one after the other and cut to milliseconds: the same
untouched file has a time that differs by one from call to call. Between the two clocks lie whole seconds in every library, so the difference can be taken once and rounded to one.
`src/legacy/ps4/system/files/host.cpp` does that for itself (`clocks_apart`).

## To ci.yml: run by hand (2026-12-26)

`ci.yml` has no `workflow_dispatch`. The x86-64 team cancels the runs of `ci`, `android` and `nue-ios` that its own pushes start, because six teams share the runners, and wants to start one whole
run when a stage is done, without an empty commit.

## To legacy-d3d11x (2026-12-26)

1. **A public place for the SPIR-V writer.** `src/legacy/d3d11x/spirv/module.hpp` (`spv::Module`) knows nothing of Direct3D, and the shader translator of PlayStation 4 writes with it.
   Suggested: `include/nue_legacy/d3d11x/spirv_module.hpp`. Until then `src/legacy/ps4/gfx/CMakeLists.txt` has that folder on its private include path.
2. **Thick tile modes** (19 and 20, volumes) and the order inside depth textures, which `tiling.hpp` does not have: PlayStation 4 titles use both. Package `ps4-gfx-render-resources`
   says in its notes which ones its textures need.
3. **Hull and domain stages** in `Gpu` have numbers and no renderer behind them. Titles of this console draw tessellated ground and characters more often than those of Xbox One.
4. **Level B as a module of its own.** `gpu.hpp`, `null_gpu`, `placed` and `tiling` are what a second console draws through; `NUE_WITH_LEGACY_PS4_GFX` builds the whole of
   `nue_legacy_d3d11x` for them. A target with those four alone would leave DXBC and `Device` out.

## To legacy-xone: the sockets of the host (2026-12-26)

`src/legacy/xone_net/host` (this machine's sockets, options and names behind one interface) is what `src/legacy/ps4/net/host` needs too; it speaks Windows' numbers and addresses. A
common module with neutral ones would serve PlayStation 4, PlayStation 3, Wii U and Switch. Until then `ps4/net` has a small one of its own.
