# legacy_dreamcast_bridge: the machine around a recompiled program

`dreamcast::Machine` ([dreamcast/bridge/machine.hpp](../../../../include/nue_legacy/dreamcast/bridge/machine.hpp)) is what recompiled code of a Dreamcast game runs in: its 16 MiB of memory, the functions that are in it now, the map of devices, guest time, interrupts, and
the addresses that belong to the processor itself. It implements two interfaces: `sh::Host`, the way out of generated code, and `machine::Bus`, what a device may ask. It knows no device, no interrupt controller and no boot ROM; the program that puts the console together gives
them to it.

Module `nue_legacy_dreamcast_bridge`, option `NUE_WITH_LEGACY_DREAMCAST_BRIDGE`, tests `nue_test_legacy_dreamcast_bridge_*`. Depends on `sh` and `machine`. The family is described in [src/legacy/sh/README.md](../../sh/README.md), who answers at which address in
`include/nue_legacy/dreamcast/dreamcast.hpp`. The runtime header of a Dreamcast project (`runtime_header` in the recompiler's configuration) is `nue_legacy/dreamcast/bridge/recomp.h`.

## A frame

```cpp
std::string error;
auto machine = dreamcast::Machine::create(&error);                         // null: the host refused 4 GiB of address space
machine->devices().add(0x005F6800, 0x1500, holly, "Holly");                // every device of the console
machine->onchip().add(0xFF000000, 0x01000000, chip, "SH7091");
machine->set_interrupts(&holly);
machine->add_code(game_module);                                            // and the boot file is in memory (dreamcast/loader)
machine->start();

uint64_t end = machine->now();
while (machine->run_until(end += kClock / 60)) {                           // false: the program asked to leave, or returned from its first function
    show_the_picture();                                                    // and read the controllers, hand over the sound
    wait_for_the_host();
}
```

`run_until` leaves the program at the first checkpoint behind the time, some cycles late. So the time of the next frame is counted from the last one that was asked for, as above, and not from `now()`. Where a run ends changes nothing for the program: cut into frames, or into single cycles, it is the
same run as in one piece, to the cycle. The vertical blank is not made here: it is an event of the video chip, and a port that prefers to stop there calls `stop()` from its own event and `go_on()` before the next run.

`stop()` may be called from anywhere (an event, a device, a host function); the program goes no further than its next checkpoint, also in the middle of an interrupt handler. `start(pc)` puts the processor's registers as a program finds them and leaves time, memory and devices alone. A host function that starts another program calls
it and returns `sh::Jump`.

## What it covers

| | |
|---|---|
| **Memory: implemented** | |
| main memory | at 0x8C000000 generated code reaches it by itself. Here: the seven views P0 to P3 of it, its four repetitions, accesses and transfers across its end |
| pairs of registers | eight bytes are two accesses of four, the first register at the lower address |
| devices | by physical address, 1, 2 or 4 bytes, or whole blocks (`Device::write_block`) |
| store queues | at 0xE0000000, and `pref`: 32 bytes to the area in QACR (`set_queue_target`), to memory or as one block to a device. What the device raises is taken before the program goes on |
| the cache as memory | 8 KiB at 0x7C000000 in both arrangements of the banks (`cache_control`), nobody there while the cache is a cache |
| registers of the chip | from 0xF8000000 in `onchip()`, with the addresses that programs use |
| memory of the host | `arena().alloc()` gives addresses from 0xE4000000, where the console has nothing. The program reaches them, more slowly than its own memory |
| addresses that nobody has | read as 0. Each is written to the log once, for reads and for writes, with `pr` and the name of the area; at most 256 (`set_report_limit`). So are reads of the boot ROM's range that a module answers (32) |
| **Time and interrupts: implemented** | |
| checkpoints | events that are due, then the most urgent interrupt that the mask and SR.BL let in, then the next one |
| handlers | called once on the host's stack; nested; an `rte` to another task; a handler that never comes back; one that is left in the middle and taken up again |
| `sleep` | time goes from event to event until an interrupt is accepted, with SR.BL set as well |
| loops that only look at memory | time goes to the next event at once (`SH_IDLE`) |
| host functions that wait | `sh::Jump` with `ctx.pc` left alone: called again after the next event |
| `trapa` | the port's answer (`set_trap`), or the guest's handler at VBR + 0x100 with TRA and EXPEVT written first. INTEVT belongs to the interrupt controller, which hears `accepted()` |
| **Code: implemented** | |
| programs that replace each other | found by their bytes when a transfer ends (`Bus::wrote_code`), when the instruction cache is emptied, wholly or by lines, and when a call finds nothing |
| a call to nowhere | a label inside a function, then a program that arrived, then the port (`set_missing`), then `machine::fatal` with the address, `pr` and the section around it |
| **Accepted, and without effect** | |
| arrays of the caches | 0xF0000000 to 0xF7FFFFFF: they read as 0 (no line is valid or dirty). Writes to the instruction cache's address table are signs for the code, the others do nothing |
| tables of the address translation | writes are taken and written to the log once. There is no MMU: programs of Windows CE do not run |
| `ocbi`, `ocbp`, `ocbwb` | memory is always up to date. The last two name lines for the next look at the code |
| **Missing** | |
| address errors | an access that is not a multiple of its size, or to nowhere, raises an exception on the console. Here it does something harmless |
| exceptions other than `trapa` | illegal instructions, the FPU's traps, the user break |
| the time of memory | accesses, cache misses, transfers and store queues cost nothing beside the instruction itself |

## How code that arrives is found

Nothing watches the stores. Four signs are looked at, each for what it says:

| Sign | What happens |
|---|---|
| a transfer ended: `wrote_code(address, bytes)` | that range is compared at once with every program that was translated |
| lines written back (`ocbwb`, `ocbp`) | remembered, as up to 16 ranges, until the instruction cache is emptied. A program that writes back more than that is working on data, and none of it is kept |
| the instruction cache emptied: `wrote_code` for all of memory, which the on-chip registers say when CCR.ICI is written, or lines emptied by their number alone | the remembered ranges at once, and the first bytes of the programs that are registered. All of memory at most once in a sixtieth of a second (`set_look_interval`): games do this every frame. When it is too soon, the look is owed and comes at the end of that time |
| one line of the instruction cache emptied | the program around it is taken out of the function table, and the next call into it compares its bytes. Host functions that a port had put into the table inside that program go as well: replace the translated function instead (`SH_WEAK_FUNC`) |

A program that copies code and gives none of these signs is found when a call finds nothing. It is not found when another program is registered at the same address; on the console its instruction cache would still have the old one as well.

## Where it differs from the console, and why

- An interrupt is taken at a checkpoint: before a jump backwards, where a function begins that calls or loops, behind writes of SR, `pref` and `sleep`. That is late by the length of a straight piece of code.
- A loop that only looks at memory costs no time of its own, only the time until it is over (`SH_IDLE` in this console's `recomp.h`; the family's own form adds one turn). Otherwise a wait that a run cuts in two would be a few cycles longer than one that is not cut.
- While a host function waits for a guest function (`Machine::call`, `sh::call_guest`) the program cannot be left. A run that ends then goes on to the first checkpoint after the host function.
- `start` gives the registers of the moment in which the disc's own start-up code enters the boot file: stack 0x8D000000, VBR 0x8C00F400, SR 0x500000F0, and the rest as the ROM left them (FPSCR 0x00040001). A program that returns from its first function is over; on the console it would return into the start-up code.
- `trapa` with SR.BL set starts the console again. Here the handler is entered, and the log says so.
- Something that waits with nothing armed on the clock is said in the log once; when not even the end of a run can come (a guest function that the host called), the program stops with the address.

## Files

| Source | What |
|---|---|
| `machine` | how it is made, the state in which a program begins, lines |
| `run` | runs, checkpoints, delivery of interrupts, everything that waits |
| `memory` | both interfaces' accesses, blocks, store queues, the cache as memory |
| `chip` | the processor's own addresses |
| `code`, `code_watch` | calls to nowhere and `trapa`; which translated programs are in memory |
| `reports`, `values` | what goes to the log once; bytes as numbers |

## Tests

The guests are functions written by hand in the form that `nue_sh_recomp` writes, with the cost of every piece, so the times that the tests expect are sums that can be checked on paper. No recompiler, no file, no device of the console.

| Test | What it checks | Where its truth comes from |
|---|---|---|
| `words` | every word of generated code compiles for this console and goes where it belongs | definition of the words (`sh/recomp.h`) |
| `memory` | the 28 views of one word, sizes, the end of the memory, devices and which one wins, pairs of registers, the cache as memory in both arrangements and switched off, the arrays, what the log says and how often, memory of the host | the address map (SH7750 manual as the research quotes it); the switched-off cases are those of katana-recomp's test of the same |
| `queues` | queues to memory and to a device that takes blocks, an area for each, one sent twice, an interrupt that a queue raises and whose handler runs before the next queue | QACR and the address as the manual composes them; the times are sums |
| `interrupts` | level, mask, SR.BL, two at once, one inside another, a handler that changes tasks, one that goes elsewhere, `stop` inside a handler and going on, a run that ends inside one | the processor's rules; the times are sums |
| `time` | runs and where they end, the registers at the start, `sleep`, waiting host functions, a program that starts another; one program with loops, interrupts, `sleep` and host functions, whole and in pieces of 1, 7, 100, 997, 3333 and 50000 cycles: time, a trace that mixes the clock in, and every interrupt are the same | the uncut run |
| `code` | programs that replace each other by each of the signs, a program that changes its own data, the time between two looks, resident code, the texts for calls to nowhere, the port's answer | definition |
| `traps` | TRA and EXPEVT in a device, the handler's registers, the port's answer, `trapa` while blocked | the processor's rules |
| `float` | one third, divided in the guest, a device, a store queue's device, a host function, an event, and between two runs: the last bit tells the rounding | IEEE 754 |

## Origin

Everything here is NUE's own; nothing was brought or ported. Read for behaviour, without copying:

| Repository | Commit | Licence | What was learned |
|---|---|---|---|
| flyinghead/flycast | b515623 | GPL-2.0 | the registers as the boot ROM leaves them; `sleep` |
| CodaLilitari/katana-recomp | ded8f8b | Apache-2.0, with a text of its author added | the registers where the boot file begins; the cache as memory when it is switched off |
| Senryoku/Deecy | 13f9a94 | MIT | an interrupt ends `sleep` with SR.BL set as well; it names the page of Hitachi's manual, which was not read here |
| KallistiOS/KallistiOS | 2c95990 | its own, of the BSD kind | how a program empties the instruction cache by its address table |
