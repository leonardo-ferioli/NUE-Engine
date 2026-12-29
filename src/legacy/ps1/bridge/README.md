# PlayStation: bridge

`ps1::Machine` (`ps1/bridge/machine.hpp`) is the machine that a recompiled program runs in: memory, code, the map of devices, the clock and the interrupt controller. It knows no device and no kernel. Those are given to
it: a device is a `mips::Device` in its map and reaches it as a `mips::Bus`; the kernel is a `ps1::KernelInterface`.

Module `nue_legacy_ps1_bridge`, option `NUE_WITH_LEGACY_PS1_BRIDGE`, tests `nue_test_legacy_ps1_bridge_*`. It needs `nue_legacy_mips` and `nue_legacy_ps1_gte`. What the console's modules agree on is in
`include/nue_legacy/ps1/ps1.hpp`; the family is described in [src/legacy/mips/README.md](../../mips/README.md).

```cpp
auto machine = ps1::Machine::create(&error);
machine->devices().add(0x1F801810, 8, gpu, "GPU");                 // each hardware module; the range that is added last wins
machine->set_kernel(&kernel);                                      // ps1/system
ps1::place_exe(exe, machine->base());                              // ps1/loader
machine->add_code(my_game_module);                                 // written by nue_mips_recomp
machine->add_overlays(my_overlay_module);                          // each one registers itself when its bytes arrive
machine->call(exe.pc, 1, 0);
```

A program for this machine is recompiled with `runtime_header = "nue_legacy/ps1/bridge/recomp.h"`, `checked_returns = true` and `checkpoints = true`. Without the last two it cannot be interrupted inside a loop, and does not
find its way back when a `longjmp` or another thread leaves its functions; the log says so when the module is added.

## How an interrupt arrives

A device calls `raise`. If the line is on in I_MASK the running code comes to its next checkpoint, which is before the next jump backwards; there `poll` gives the devices their time and calls
`KernelInterface::interrupt` when the status register has IEc and the line (bit 10) and no other exception is running. The kernel saves the registers, runs the program's handlers with `Machine::call` and puts the registers
back; the program goes on at `ctx.pc`. What the exception does to the status register, the cause and EPC is the kernel's to write (`status_pushed`, `status_popped`), because the program looks for them in the kernel's own
control block.

Whatever lets a waiting interrupt through (I_MASK, `mtc0`, `rfe`, the end of a critical section, the end of another exception) has the same effect as a new one: it is taken at the next checkpoint, not at the next event.

A host function that waits calls `poll(ctx, true)`: the time goes on to the next event. When there is none, the program would wait for ever, and the machine stops with the address.

## How code is found

- The program's own code is there from the start (`add_code`).
- What the game loads later was recompiled apart, and is known by the hash of its bytes (`add_overlays`). It is looked for when the instruction cache is flushed (by the kernel, or by the program itself with the cache
  isolated), when a transfer ends (`wrote_code`), and when a call finds no function.
- A function whose bytes have changed is forgotten. A call to it does not run what was there before.
- A call to an address without code stops the program. The message has the address, the caller, what is in memory there, and the overlays that are known for the place.

Changes of an overlay's data do not matter once it is recognised. It has to be recognised before the program changes them, and that is what the flush after loading does.

## What it does

| | |
|---|---|
| memory | 2 MiB of RAM, the scratchpad, expansion port 1 (empty: 0xFF), in the views at 0, 0x80000000 and 0xA0000000 |
| ROM | zeros, with the fields that programs look for: the kernel's date (0xBFC00100), the kind of machine, a version text, `System ROM Version ...` with the region's letter at 0xBFC7FF52 (`set_region`). The kernel's module fills the character sets |
| I_STAT, I_MASK | 8, 16 and 32 bits; eleven lines |
| coprocessor 0 | status register, cause (bit 10 is the line as it is now), EPC, PRID = 2, `rfe` |
| isolated cache | stores while bit 16 is set reach 4 KiB that are put back afterwards |

## What it takes and does nothing with

- The bus configuration (0x1F801000 to 0x1F801023), the memory size (0x1F801060) and the cache control register (0xFFFE0130): they read as they were written, and begin as the console's kernel leaves them.
- The registers for breakpoints (BPC, BDA, their masks, DCIC): they keep their values, because programs keep numbers in them. A breakpoint never hits; the log says once that one was set.
- Expansion port 2 (0x1F802000): reads as ones, writes are lost.
- An access to a register that no device has: 0, and a line in the log for each address.
- Software interrupts (bits 8 and 9 of the cause): the bits are kept and nothing is delivered; the log says so once.

## What is missing

- Exceptions for wrong addresses: an access that is not aligned, or to memory that is not there, does not reach the program's handler. The second ends the process.
- `bc0f`, `bc0t` read a line that is always 0. TLB instructions, which the processor does not have, stop the program.

## Where it differs from the console

- RAM is seen four times in the first 8 MiB of the console. Here those are 8 MiB of memory: an access beyond the first two does not fault, and does not reach the first two. Code is told apart by the same address bits.
- ROM and expansion port 1 can be written.
- The instruction cache is not there. A program that changes code and runs the old one from the cache, on purpose, finds the new one. The recompiled function of changed code is only forgotten when somebody says that
  code was written, or when a call finds none.
- While the cache is isolated only stores to the first 4 KiB are kept away from memory. That is what every flush does; a store elsewhere arrives.
- A store of 8 or 16 bits to a register of 32 changes those bits. On the console the whole register of the processor is on the bus, and some devices take all of it.
- The upper half of I_STAT and I_MASK reads as 0; there it is what was on the bus before.
- Accesses take no time of their own: a load from ROM costs what one from RAM does.

## Files

| | |
|---|---|
| `machine.cpp` | memory, `poll`, system calls, the way to the devices |
| `controller.*` | the machine's own registers as a device |
| `coprocessor.cpp` | coprocessor 0 and the isolated cache |
| `overlays.cpp` | which code is in memory, and what is said when there is none |
| `rom.*` | the fields of the ROM |

## Tests, and where their truth comes from

The guests are assembled by the tests and recompiled by `nue_mips_recomp`: a program (`make_main.cpp`) and two overlays for one address, each on its own (`make_overlays.cpp`). `TestKernel` in `bridge_support.hpp` is the
smallest kernel that takes an interrupt.

| Test | |
|---|---|
| `words` | the words of generated code compile over this console's memory |
| `machine` | the views of memory; the fields of the ROM; address, width and value of accesses as a device gets them from guest code, with addresses in the code and in a register; the machine's own registers; coprocessor 0; a flush by hand; a call to a label inside a function; the messages when it stops |
| `interrupts` | a loop that waits for a word which the guest's handler writes ends, with every register as it was; a device that is given a command, works for some time and raises its line; a critical section; I_MASK, `mtc0` and `rfe` let a waiting interrupt through; a host function that waits |
| `overlays` | two overlays at one address, swapped by a copy and a flush, by transfers, by a call without either, and with the cache isolated by hand; functions that are written over; an overlay whose data changes |

The addresses of registers and fields and the bits of coprocessor 0 are those of the psx-spx notes. That I_MASK keeps eleven bits, and what a read of 8, 16 and 32 bits gives after 0x12345678 was written, is recorded from a
console in ps1-tests (`cpu/io-access-bitwidth/psx.log`). The rest is the definition of the instructions, worked out in the tests. No program of the console was run.

## Origin

Everything here was written for NUE. Facts were read in the psx-spx notes (`psx-spx/psx-spx.github.io`, commit `6d7d1bc106a7e0b616b0330fe58401ab1ba57f0f`), which have no licence: no text and no tables were taken. How a
kernel flushes the cache and answers `rfe` was read in OpenBIOS (`pcsx-redux/nugget`, commit `2b06a86e4fb5f2ef3b55effd44c76827576ab759`, MIT), how another recompiler finds overlays in RecompOne (`BlackLabelHQ/RecompOne`, commit
`23ba391b3535eb8f0890640d411e3217384e3475`, MIT). The values of I_MASK are from ps1-tests (`JaCzekanski/ps1-tests`, commit `f727802fead11f1daa7549285548392ef87749cb`, MIT, (c) 2020 Jakub Czekański). No code was brought
from outside.
