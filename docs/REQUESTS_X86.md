# Requests from the x86 team (Xbox)

Nothing here blocks the modules: each has a way without it, said in the row.

## To core

| # | Request | Why, and until then |
|---|---|---|
| 1 | `nue/vm.h`: map the same memory at several places of a region (`MapViewOfFile3` on placeholders; `memfd_create` or `shm_open` with `mmap(MAP_FIXED)`; `mach_vm_remap`), in units of 64 KiB | The Xbox sees its 64 MiB of RAM at `0x80000000` and again at `0xF0000000`; the Xbox 360 has three views. Until then recompiled code folds the second view into the first with a comparison at each access through a register |
| 2 | `docs/ABI.md`, table of 2.4, row "Exceptions": "host C++ exceptions never cross into guest frames" | In the Xbox One layer and here, `__except`, `catch`, `longjmp` and the end of a thread cross the recompiled frames as C++ exceptions, and host functions let them pass. The sentence should say so for recompiled code |
| 3 | `docs/ABI.md` 2.3 and 2.5, token ranges (DECISION 2 of `GUEST_MEMORY.md`): not one range for every guest | `0xF0000000` and `0xF1000000` are RAM on the Xbox. This layer uses `0xB0000000` to `0xB01FFFFF` |
| 8 | `src/core/os_util.cpp`, `file_time_to_unix_ms`: convert a file's date with `std::chrono::clock_cast` or the platform's own call | It takes the time twice, once from each clock, so `modified_unix_ms` of a file that nobody touched moves by a millisecond from one `nue_vfs_stat` to the next. `system/io` takes two dates within two seconds for the same |

## To the owners of the other legacy modules

| # | To | Request | Why, and until then |
|---|---|---|---|
| 4 | x64, x360 | A common folder for the outside code of the recompilers: Zydis and Zycore (x64 and x86), toml++, fmt and simde (x360, ppc, x64, x86) | Each family now points into the folder of the one that brought it. The x86 branch brings Zydis at `src/legacy/x64/third_party`, byte for byte the files of the x64 team, so that the branches join with one copy |
| 5 | d3d11x | The SPIR-V writer (`src/legacy/d3d11x/spirv/module.hpp`) as a public header | Copied to `src/legacy/xbox/gfx/spirv/module.hpp`. The PowerPC team writes a module for the same purpose (`spirv_kit`) |
| 6 | xone, ppc | The fiber switch as one shared piece | Three copies of one file: `xone/kernel/fiber_switch`, `ppc/runtime/fiber`, `x86/runtime/fiber` |

## To the texture module

| # | Request | Why, and until then |
|---|---|---|
| 7 | Swizzled (Morton) 2D, cube and 3D layouts, 8-bit palettes, YUV 4:2:2 | The formats of the console's graphics chip. Done inside `src/legacy/xbox/gfx/texture` |
