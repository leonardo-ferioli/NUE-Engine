# Third-party code of the ARM family (`src/legacy/arm`, `arm_interp`, `handheld`, `tile2d`, `lcd`)

What the four consoles share. Each console has a register of its own: [Switch](THIRD_PARTY_SWITCH.md), [Nintendo 3DS](THIRD_PARTY_N3DS.md), [Nintendo DS](THIRD_PARTY_NDS.md),
[Game Boy Advance](THIRD_PARTY_GBA.md). Commits are the ones that were read on 2026-12-26.

## In the tree

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| Decode tables: bit patterns of A32, T32, VFP and A64 | `src/legacy/arm/third_party/dynarmic` | [azahar-emu/dynarmic](https://github.com/azahar-emu/dynarmic) `a466015`, of [merryhime's](https://github.com/merryhime/dynarmic) | 0BSD (`LICENSE.txt` there) | no (tool) |
| NEON and floating point of A64 in portable C: `simd.h` (two lines changed, marked), `simd_fp.h`, `fma.c` | `src/legacy/arm/third_party/totk-pc-recomp`, with `cpu.h` and `undef.h` of NUE's own | [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd03e489b5e09f150e7b684aa77ed0342a3e`, after [peiikai/LASRecomp](https://github.com/peiikai/LASRecomp) `da35b83a9611d046a9a681aae668d7085954d37f`; `fma.c` after [musl](https://github.com/kraj/musl) `5a56ad13e1e0790c06122978aad2a14d6b9efc1a` (`fma.c`, `fmaf.c`, `scalbn.c`) | MIT: Copyright (c) 2026 Valiantsin Dzerakh, (c) 2026 Peiikai, (c) 2005-2020 Rich Felker and contributors (`src/legacy/arm/licenses/totk-pc-recomp-MIT.txt`) | **yes** |
| Processor modes and banked registers | `run/a32/modes.cpp` follows `runtime/core.cpp` | [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b` | MIT, Copyright (c) 2026 Samuele Voltan (`src/legacy/arm/licenses/ndskit-MIT.txt`) | **yes** |
| The 32-bit emitter: the shape of its output, liveness of flags, block transfers | `src/legacy/arm/a32/emit`, `a32/passes/flags.cpp` follow `recomp/emit.py` (Python, translated and changed) | the same | MIT (the same file) | what it writes is |
| Interpreter for 32-bit code without a translation | `src/legacy/arm_interp` follows `runtime/interp.cpp` (changed: calls take no host stack, three architectures, costs; ARMv6 and VFP are NUE's) | [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b` | MIT, Copyright (c) 2026 Samuele Voltan (`src/legacy/arm_interp/licenses/ndskit-MIT.txt`) | **yes**, when a port links it |
| Rules for functions that only pointers name | `src/legacy/arm/a32/analyse/pointers.cpp`, after `recomp/discover.py`; the values of `state.hpp` follow its idea | [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b` | MIT, Copyright (c) 2026 Samuele Voltan (`src/legacy/arm/licenses/ndskit-MIT.txt`) | no (tool) |
| How a function of Metrowerks' compiler begins | `src/legacy/arm/a32/analyse/start.cpp`, after `lib/src/analysis/{function_start,illegal_code}.rs` (Rust, translated) | [AetiasHax/ds-decomp](https://github.com/AetiasHax/ds-decomp) `3b2df91` | MIT, Copyright (c) 2025 Aetias (`src/legacy/arm/a32/analyse/licenses/ds-decomp-MIT.txt`) | no (tool) |
| Jump tables and landing pads of A64 | `src/legacy/arm/a64/analyse`: `values`, `machine`, `facts`, `solve`, `jumptables`, `graph` follow `recomp/jumptables.py` (Python, translated and extended), `eh_frame.cpp` its reading of `.gcc_except_table` | [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd03e489b5e09f150e7b684aa77ed0342a3e` | MIT, Copyright (c) 2026 Valiantsin Dzerakh (`src/legacy/arm/a64/analyse/licenses/totk-pc-recomp-MIT.txt`) | no (tool) |
| Which loops of 64-bit code wait for another thread | `src/legacy/arm/a64/analyse/spins.cpp`, after `tools/spin_waits.py` there (the rule; written anew) | the same, which has it from [seedds/nxnative](https://github.com/seedds/nxnative) `6d349844880eb0527be77d7e0e4b8d999c0ae2f4` | MIT, Copyright (c) 2026 Valiantsin Dzerakh, Copyright (c) 2026 seedds (the same file) | no (tool) |
| Four known answers of ARMv6 instructions | `tests/legacy/arm/test_a32_media.cpp`, from `tests/A32/test_arm_instructions.cpp` and `test_thumb_instructions.cpp` | [azahar-emu/dynarmic](https://github.com/azahar-emu/dynarmic) `a466015` | 0BSD (`src/legacy/arm/third_party/dynarmic/LICENSE.txt`) | no (test) |
| Known answers of A64: rounding to integers, `fmax` and its kin, four fused operations | the rows of `tests/legacy/arm/a64/float/known.hpp` that name them, from `tests/fp/FPToFixed.cpp`, `tests/A64/fp_min_max.cpp` and `tests/A64/a64.cpp` | [azahar-emu/dynarmic](https://github.com/azahar-emu/dynarmic) `a466015` | 0BSD (`src/legacy/arm/third_party/dynarmic/LICENSE.txt`) | no (test) |
| Known answers of A64: Advanced SIMD | `tests/legacy/arm/test_a64_simd_dynarmic.cpp`, the operands and results of `tests/A64/a64.cpp` | the same | 0BSD (the same file) | no (test) |
| 26,912 answers of an ARM11 to `vadd.f32` and `vsub.f32` | `tests/legacy/arm/a32/vfp_vectors/vadd_vsub.bin`, made by `make.py` there from `tests/A32/vfp_v{add,sub}_f32.inc` | the same | 0BSD (the same file) | no (test) |
| Two interpreters: ARM7TDMI and ARM946E-S | `tests/legacy/arm/a32/third_party/armajitto`: `fuzzer/interp/{arm7tdmi,arm946es}.hpp` and `arm/` as they are; `tests/legacy/arm/suites/a32/oracle` has what they include of others, written anew from its use, and the functions of `core/system_interface.hpp` | [StrikerX3/armajitto](https://github.com/StrikerX3/armajitto) `baa950a9c2da509f68076eb6d62ee7bc34256de7` | MIT, Copyright (c) 2022-2024 StrikerX3 (`LICENSE.txt` there) | no (test) |
| 2,880 recorded instructions of an ARM7TDMI | `tests/legacy/arm/a32/third_party/singlesteptests/cases.bin`, chosen from `v1/*.json.bin` by `a32/single_step/make_cases.py` | [SingleStepTests/ARM7TDMI](https://github.com/SingleStepTests/ARM7TDMI) `e3097d88d428752736b949d94c094d5da50f0db6` | MIT, Copyright (c) 2024 SingleStepTests (`LICENSE` there); question 1 below | no (test) |
| Which of those cases the recording has wrong | `tests/legacy/arm/a32/single_step/asides.cpp`, six rows after `tests/arm7tdmi/arm7tdmi.cpp` (the facts; no code) | [ares-emulator/ares](https://github.com/ares-emulator/ares) `620acad` | ISC | no (test) |
| The random functions of the instruction test | `tests/legacy/arm/a32/random/{program,control}.cpp`, after `recomp/selftest.py` (Python, translated and changed) | [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b` | MIT, Copyright (c) 2026 Samuele Voltan (`tests/legacy/arm/a32/random/licenses/ndskit-MIT.txt`) | no (test) |
| Tests of a Game Boy Advance image | `tests/legacy/arm/a32/roms/own.hpp`, 22 tests after `arm/*.asm` and `thumb/memory.asm` (assembly, translated) | [jsmolka/gba-tests](https://github.com/jsmolka/gba-tests) `a7113b6` | MIT, Copyright (c) 2019 Julian Smolka (`tests/legacy/arm/a32/roms/licenses/gba-tests-MIT.txt`) | no (test) |
| Recorded results of 17 forms of A64 instructions, with their inputs | `tests/legacy/arm/a64/traces/third_party/vixl/sample.bin`, made by `a64/traces/make_traces.py` from `test/aarch64/traces/*.h`, `test-simulator-inputs-aarch64.h` and the calls of `test-simulator-aarch64.cc`; `traces.cpp` there repeats what that file does with them (written anew). The other 1,379 forms are fetched (`a64/traces/fetch.cmake`), not in the tree | [Linaro/vixl](https://github.com/Linaro/vixl) `59921852720418d0c27d443167af0df387f78f4e` | BSD-3-Clause, Copyright 2015, VIXL authors (`LICENCE` there) | no (test) |
| Known answers of A64: 69 programs of 1 to 19 instructions, with the registers before and after 1,352 runs | `tests/legacy/arm/a64/known/cases.inc`, written by `make_cases.py` there from `tests/A64/a64.cpp`, `fp_min_max.cpp` and `fibonacci.cpp` | [azahar-emu/dynarmic](https://github.com/azahar-emu/dynarmic) `a466015` | 0BSD (`src/legacy/arm/third_party/dynarmic/LICENSE.txt`) | no (test) |
| An unwinder for the C++ exceptions of a guest: it is compiled for ARM and recompiled | `tests/legacy/arm/a64/compiled/third_party/libunwind`, 21 files of release 12.0.1, unchanged. The functions behind `throw` (`a64/compiled/abi`) are written anew after the Itanium C++ ABI | [llvm/llvm-project](https://github.com/llvm/llvm-project) `fed41342a82f5a3a9201819a82bf7a48313e296b`, `libunwind` | Apache-2.0 with LLVM's exceptions (`LICENSE.TXT` there) | no (test) |
| toml++, fmt (headers) | `src/legacy/x360/third_party`, used from there | see [THIRD_PARTY_X360.md](THIRD_PARTY_X360.md) | MIT | no (tool) |
| Packed formats of the BIOSes and of programs | `src/legacy/handheld` | NUE: written from their descriptions (the notes of this work, after GBATEK) | NUE's own | yes |
| Host fibers | `run/common/fiber.cpp` | NUE: began as `src/legacy/xone/kernel/fiber_switch.cpp` | NUE's own | yes |

## To be brought in by the packages that need it

| Component | For | Origin | Licence |
|---|---|---|---|
| Discovery (Python) | 32-bit front end | [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b4730f3fa1e815d9f4756d5dffc4612ab4` | MIT |
| `arm.gba`, `thumb.gba` | tests, fetched by `tests/legacy/arm/a32/roms/fetch.cmake` for the workflow | [jsmolka/gba-tests](https://github.com/jsmolka/gba-tests) `a7113b67e63f83a9b321696ddd7042ccfad6c881` | MIT; the images carry Nintendo's header logo, so they are not in the tree |
| A64 assembler in C++ | tests | [merryhime/oaknut](https://github.com/merryhime/oaknut) `94c726ce0338b054eb8cb5ea91de8fe6c19f4392` | MIT |

## Studied and written anew

Nothing of these is copied. What NUE does the same way was written from the description in public documentation and in the notes of this work.

| Repository | Licence | What was learnt |
|---|---|---|
| [fearkov/3dsrecomp](https://github.com/fearkov/3dsrecomp) `d143f2c` | none | every return point an entry; registers in locals |
| [mohammed-hajwani/any3ds](https://github.com/mohammed-hajwani/any3ds) `6d22a13` | GPL-2.0 | traps of compiler-made ARM11 code |
| [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b`, `runtime/{core,coro,machine}.cpp` | MIT | an overlay's function runs only while its bytes are in memory (`run/a32/compare.cpp`, written anew); a host stack for each thread that the game switches |
| [fearkov/zakuro](https://github.com/fearkov/zakuro) `14e5786`, `recompiled.rs` | MIT | modules at addresses that are known at run time; nothing of it is in the tree |
| [fearkov/zakuro](https://github.com/fearkov/zakuro) `14e5786`, `arm/media.rs` | MIT | which rules the ARMv6's instructions on parts of registers have; `media.h` computes them another way (whole words at once), from ARM's description |
| [fearkov/zakuro](https://github.com/fearkov/zakuro) `14e5786`, `vfp.rs` | MIT | that programs of the console use short vectors, and that moves must not flush. Not translated: `vfp.h` follows ARM's manual of the processor (DDI 0360F), which says more |
| [hoanglt1223/anygba](https://github.com/hoanglt1223/anygba) `6c9f1e6` | MIT | the cycles of a block summed while translating (`a32/passes/time.cpp` counts them anew, from the ARM7TDMI's table) |
| [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd0`, `simd_c.py` | MIT | that the text of an instruction of Advanced SIMD can be one call by name. Its emitter was not needed: `src/legacy/arm/a64/emit/simd` has its own list, and whole numbers have functions of their own |
| [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd0`, `runtime/dispatch.c`, `runtime/hostfn.c` | MIT | that a table over the code answers faster than a hash, and that host functions need addresses of their own. `run/a64` has another table (a bit for each instruction and a count) and answers while modules come and go |
| [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd0`, `recomp/vlocals.py` and the flags in its emitter | MIT | that the registers a function names most belong in local variables, loaded at its head and stored before calls and returns, that a function with an unknown form is better left alone, and how many registers paid on a whole game. `src/legacy/arm/tool/locals` follows values along the ways through a function instead, for both sets of instructions; no code of it is here |
| [seedds/nxnative](https://github.com/seedds/nxnative) `67b5e6d` | MIT | nothing for `run/a64`: it runs the console's code as it is on a processor of the same kind, and has no table of functions at that commit |
| [BluetufieBugado/SuperMarioWonderRecomp](https://github.com/BluetufieBugado/SuperMarioWonderRecomp) `9ecad0c` | MIT | the notes of this work have its jump tables and flags of A64; nothing of it is in the tree |
| [mstan/gbarecomp](https://github.com/mstan/gbarecomp) `b86cc17`, [RetroPortingToolKit/ndsrecomp](https://github.com/RetroPortingToolKit/ndsrecomp) `cc687bb` | PolyForm Noncommercial 1.0.0 | finding functions, overlays |
| [To-Recomp/nxrecomp](https://github.com/To-Recomp/nxrecomp) `5eef506`, [drakolordx7/nxrecomp](https://github.com/drakolordx7/nxrecomp) `0a9fe46`, [scarletnx/ScarletNX](https://github.com/scarletnx/ScarletNX) `e1ceb81` | GPL-3.0 | landing pads through a host exception; what an A57 does that others do not |
| [hoanglt1223/anygba](https://github.com/hoanglt1223/anygba) `6c9f1e6`, `runtime/src/ppu`; [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b`, `runtime/gpu2d.cpp`; [skylersaleh/SkyEmu](https://github.com/skylersaleh/SkyEmu) `c40cef7`, `src/gba.h`, `src/nds.h` | MIT | `tile2d`: which rules the two 2D engines have. Nothing was translated: one engine for both consoles needed another cut |
| [mgba-emu/mgba](https://github.com/mgba-emu/mgba) `da012a3`, `software-obj.c`, `video-software.c`, and its issues 2443, 2809 and 2824 | MPL-2.0 | `tile2d`: what was measured on a Game Boy Advance: a hole of an object gives its priority away, tall objects at the lower edge, mosaic of objects |
| [nba-emu/NanoBoyAdvance](https://github.com/nba-emu/NanoBoyAdvance) `55b5cf0`, `sprite.cc`, `merge.cc`, `window.cc`, `background.cc` | GPL-3.0 | `tile2d`: what an object costs in cycles, that blending rounds and that green has six bits. Facts of the hardware; the code is another |
| [melonDS-emu/melonDS](https://github.com/melonDS-emu/melonDS) `068ef39`, `GPU2D.cpp`, `GPU2D_Soft.cpp`, `GPU_ColorOp.h` | GPL-3.0 | `tile2d`: the six bits a channel of the Nintendo DS, how it rounds, how the 3D picture blends. Facts of the hardware; the code is another |

## Questions for the owner

None of them stops the work.

1. SingleStepTests/ARM7TDMI is MIT and its data was made by running NanoBoyAdvance (GPL-3.0). It is the output of a program, not its code.
2. The byte patterns that recognise ARM's own division routines exist only in fearkov/3dsrecomp (no licence). **Pending**: they would be made again from a routine that a free toolchain links.
3. Rust code under the MIT licence that is translated line by line keeps its notice, as a copy would.
4. The header set for NEON goes into every Switch port: three notices, in one file under `src/legacy/arm/licenses/`.
