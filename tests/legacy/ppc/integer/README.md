# Integer, compare, rotate, load and store, system instructions of the PowerPC recompiler

What `src/legacy/ppc/recomp/{integer,compare,rotate,load_store,string,system}.cpp` translate, and what the tests of this folder, of `../memory` and of `../system` check.
All of it runs as recompiled code, for the 750 family (32-bit mode) and for the Cell (64-bit mode).

## Translated

Every instruction of `Ext::Base` and `Ext::Ppc64` of `isa/ops.inc` that is not a branch and not floating-point arithmetic. `coverage.cpp` walks the table and fails when one is
missing.

| Group | Notes |
|---|---|
| add, subtract, multiply, divide, with `o` and `.` | CR0, CA and OV look at 64 bits on the Cell and at 32 elsewhere; OV of `mullwo` and `divwo` is that of the word on both |
| logic, extend, count zeros | |
| compare, condition register, `mcrf mcrxr mfcr mfocrf mtcrf mtocrf` | `L` has no meaning on a processor without doublewords |
| rotate and shift | printed as a shift or a mask where they are one |
| loads and stores of 8 to 64 bits, algebraic, byte-reversed, with update, `lfs lfd stfs stfd stfiwx` | through `PPC_LOAD_*` and `PPC_STORE_*`, so `slow_above` holds for each access; stores in `Unit::pipe_stores` become `PPC_PIPE_*` |
| `lmw stmw lswi stswi lswx stswx` | whole registers move as words, the rest of a string as bytes, `lswx` and `stswx` as bytes only |
| `lwarx stwcx. ldarx stdcx. dcbz dcbzl` | functions of `memory.h`. `stwcx.` writes `ctx.cr0` inside of `ppc_store_conditional` |
| `mfspr mtspr mftb mfmsr mtmsr mtmsrd` | XER, LR, CTR, the time base; fields of the context: VRSAVE on the Cell, and SRR0-1, SPRG0-3, GQR0-7 (912-919, 896-903 on the Espresso too), HID2 on the 750 family. Any other number goes to `hooks->mfspr` and `mtspr` |
| `sc rfi tw twi td tdi sync isync eieio` | hooks and barriers |

## Accepted and ignored

`dcbf dcbi dcbst dcbt dcbtst icbi`: there is no cache to keep up to date. Code that the guest writes itself is no matter of these instructions but of whoever finds such code.

## Stops

They are translated into `PPC_STOP(Unimplemented, ...)` with their text. They are no error of the translation, because the debugger that the SDKs of GameCube and Wii link into games
contains them; a program that gets to one is told which.

| Instructions | Why |
|---|---|
| `mfsr mfsrin mtsr mtsrin mtsrd mtsrdin`, `slbia slbie`, `tlbie tlbsync` | segments and translation tables. Guest addresses are translated by no table here: GameCube and Wii programs use the block registers, which are SPRs, and the others have a system that is not in the guest |
| `eciwx ecowx` | the external control port; no console has a device on it |
| `rfid` | the return from an exception of a 64-bit system, which is not in a PlayStation 3 program (GameCube and Wii have `rfi`) |

## Where a result is not that of the definition

- **A divide without a result** (by zero, or the lowest number by -1). 750 family: -1 when the dividend is negative, else 0, as measured on the hardware by the authors of Dolphin and
  decaf-emu. Cell: 0; the architecture says nothing, no measurement was found, and it is what RPCS3 gives.
- **The upper half after `divw` on the Cell** is 0 (open in the architecture, and so are the first three bits of CR0 after `divw.` and `mulhw.`). `mulhw` extends the sign, as Andrew
  Church's test measured it.
- **`mfocrf`** gives 0 outside its field, and all fields of a mask with more than one bit.
- **Forms the architecture forbids** do what the processors do: an update with `rA = 0` uses register 0, a load with update into its own address register leaves the address there,
  `lmw` over its own address register loads it.
- **XER** keeps SO, OV, CA and the byte count. A Broadway keeps bits 16 to 23 as well.
- **A reservation** is a compare and swap of the value that was read: somebody else's store of the same value goes unnoticed, and `stwcx.` to another address than `lwarx` succeeds only
  when the same value lies there (`src/legacy/ppc/README.md`).
- **`lfs` and `stfs` while the host flushes denormal numbers to zero** (FPSCR[NI], and the vector mode of the Cell): `ppc_from_single` and `ppc_to_single` convert with the host's
  arithmetic, so a denormal single becomes 0. In the normal mode they are exact.

## The tests

All of them ran and passed in CI on Linux x64, Linux ARM64 and Windows x64 (`legacy-ppc`, run 52045241360). On Android nothing of this is built: the recompiler is a tool of the
development machine. Nothing was compared with a console here: the models are written from the architecture, and what the processors do beyond it comes from the sources named above.

| Test | What |
|---|---|
| `nue_test_legacy_ppc_integer_750`, `_cell` | 1,476 and 1,909 instruction words, among them each one that writes over its own operands, over all pairs of 18 or 31 edge values and two states of XER (3.6 million calls on the Cell), against `reference.hpp`: a model written from the definitions, bit by bit. Compared are all registers, CR and XER, LR and CTR. On the 750 the upper halves hold noise. `known.hpp` has 83 results worked out by hand, mostly where the two modes differ. A last case holds the code of each instruction against the model of the next one in the list, which has to fail |
| `nue_test_legacy_ppc_integer_coverage` | the table of instructions against the five groups; relocated immediates and pipe stores in every instruction that can have them (the text) |
| `nue_test_legacy_ppc_memory_750`, `_cell` | 457 and 555 loads and stores at aligned and odd addresses against a model, with the page around; reservations, also of four threads on one counter |
| `nue_test_legacy_ppc_memory_slow_750`, `_slow_cell` | the same with `slow_above`: the hooks get each access with its width, address and value, and none below the limit |
| `nue_test_legacy_ppc_memory_marked` | the bytes that arrive in the pipe; immediates that follow a module to another address |
| `nue_test_legacy_ppc_system_gekko`, `_espresso`, `_cell` | special registers in the context and with the bridge, MSR, time base, `sc`, `rfi`, every trap condition, what does nothing, what stops |
