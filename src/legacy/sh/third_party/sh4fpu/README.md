# The SH-4's `fipr`, `ftrv`, `fsca` and `fsrra`

An integer model of the block of the chip that runs these four instructions: its multipliers, which cut bits off, its aligner, its adder and its single rounding.

| File | What |
|---|---|
| `sh4fpu.cpp`, `sh4fpu.h` | unchanged from [mamedev/mame](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/devices/cpu/sh/`. MIT by their first lines ("license:MIT, copyright-holders: Stefanos Kornilios Mitsis Poiitidis, R. Belmont"); text in [LICENSE](LICENSE). MAME as a whole is GPL-2.0, and says itself that single files may be under other terms |
| `emu.h` | NUE's own: the few names that `sh4fpu.cpp` uses of MAME's header of the same name, so that the file needs no change |

The comment at the top of `sh4fpu.cpp` says how the chip works and where that is known from. Compiled without warnings, as everything in `third_party`.

NUE calls it through `include/nue_legacy/sh/ops/vector.hpp` and `src/legacy/sh/runtime/vector.cpp`, which add the registers, FPSCR.PR, tables for `fsca` (65,536 sines for each rounding, filled when the first one is asked for) and a
faster form that is not exact. The whole of floating point is described in [analyse/modes.md](../../analyse/modes.md).

To update it: copy the two files, look whether they use more names of `emu.h`, and run `nue_test_legacy_sh_vector`.
