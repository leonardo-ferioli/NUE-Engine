# dol_bridge: the processor of GameCube and Wii around recompiled code

A game of these consoles contains its operating system, and here that runs recompiled like the rest: its scheduler, its message queues, its drivers. The bridge is what they stand on:
memory with its second views, registers, the clock, interrupts, the special registers of the processor. The contract is in `include/nue_legacy/dol/bridge/guest.hpp` (the machine) and
`bus.hpp` (what a device sees of it); `testing.hpp` has a machine for tests of devices.

| Folder | What it does |
|---|---|
| `machine/` | `create`, `run` (start, polls, waits, the end); `slow`, `pipe`, `ram` (addresses from 0xC0000000 on); `special`, `locked_cache`, `timebase` (special registers); `events`, `real_clock`, `stepped_clock`; `lines`, `choose`, `take`, `os_context`, `rfi` (exceptions); `functions` (the table, replacements) |
| `bus/` | which device a register belongs to |
| `symbols/`, `modules/` | functions of the SDK that the host answers, and modules that the game links: package dol-threads |

```cpp
dol::GuestDesc desc;                                    // a GameCube. For a Wii: wii = true, bus_clock = 243000000
std::string error;
auto guest = dol::Guest::create(desc, &error);
guest->bus().attach(0x0C002000, 0x100, video);          // physical addresses; each device gets guest->machine() when it is made
guest->set_pipe(&graphics);
ppc::place(guest->arena(), program);
guest->add_module(game_module);                         // what nue_ppc_recomp wrote
guest->replace(0x80012340, &my_function);
guest->start(program.entry);                            // until stop(), from any thread, or the end of the program
```

## What a port sets in the recompiler's configuration

| Key of `[main]` | Value | Without it |
|---|---|---|
| `slow_above` | `0xC0000000` | registers and the views without a cache are plain memory: nothing works |
| `gather_pipe` | `0xCC008000` | works, slower: each store to the graphics pipe goes through a hook |
| `poll_loops` | `true` | a loop that waits for an interrupt never ends |
| `host_functions` | every address given to `replace` | calls that the recompiler made by name go to the game's own function: only calls through pointers find the replacement |

The options that keep registers in locals may be on.

## Memory

| Address of the program | What is there |
|---|---|
| 0x80000000 | main memory, 24 MB (`memory1`) |
| 0x90000000 | the Wii's second memory, 64 MB (`memory2`) |
| 0xC0000000, 0xD0000000 | the same bytes, for the guest only: recompiled code asks a hook |
| 0xC8000000 | the window of the frame buffer: whoever is attached at 0x08000000 |
| 0xCC000000, 0xCD000000 | registers, through the bus at 0x0C000000 and 0x0D000000. A double is two accesses of 32 bits |
| 0xCC008000, the whole page | the write-gather pipe |
| 0xE0000000 | the locked cache, 16 KB |
| 0x20000000 to 0x70000000 | `arena().alloc`: for host code, where the console has nothing |

A register without a device, and an address with nothing behind it, reads as 0 and takes writes; each is named once in the log.

The pipe hands on whole blocks of 32 bytes. A rest waits for more: programs end a list with 32 bytes of zeros. `sync` and `sc` push nothing out.

## Time

The time base runs at a quarter of the bus clock. With `real_time` it follows the host's steady clock and never goes back; when nobody has looked at it for a second, the host was
suspended or stood in a debugger, and that time does not count. Without `real_time` it moves by half a tick for each backward branch, by one tick for each reading, and in `wait()` to the
next event: the same in every run.

Events run in the order of their time, in polls and in `wait()`, never inside one another and never in the middle of the guest's code. A device that repeats itself asks for
`previous + period`, not for `now() + period`: with the real clock an event is a little late, and that would add up.

## Interrupts

Lines are levels, and may be set from any thread. When one of them passes the mask, the next backward branch looks (from another thread: within `loop_budget` branches), and so do `mtmsr` that
sets EE and `wait()`. Then, as the SDK's dispatcher does:

1. The device's own status register says which of the 28 numbers it is (memory interface, DSP interface, streaming, expansion; the other lines have one number each).
2. Numbers in the program's masks (0x800000C4, 0x800000C8) wait. Of the rest the first one in this order is served: 23, 25, 0 to 4, 22, 24, 27, 18, 19, 26, 6 to 16, 20, 21, 5, 17.
3. The registers go into the program's current context (0x800000D4), with the mark that an exception saved them.
4. The handler at 0x80003040 + 4 * number is called on the running stack with r3 = number, r4 = the context, EE off, between a lock and an unlock of the scheduler.
5. The scheduler gets its turn, and the interrupted code its registers back: all of them, for in recompiled code the context may hold older numbers than the code itself has.

The decrementer is exception 8, with the handler at 0x80003020. The SDK's handler does not return: it loads its own context, and that is a second way out of step 4.

A handler that turns EE on is interrupted only when it has put another context in place, because the console, too, would write over the registers of the thread otherwise. A number without a
handler is named in the log and stays; it does not keep `wait()` from sleeping. At most 64 exceptions are served in one go, so a handler that acknowledges nothing slows the game and does not
stop it.

## Special registers

| Register | What it does |
|---|---|
| DEC (22) | counts down with the time base; passing zero raises exception 8, once, and a new value does not call it back |
| TBL, TBU (284, 285), written | move the time that `mftb` reads. The clock of the devices does not change |
| PVR (287) | 0x00083214, on the Wii 0x00087102; cannot be written |
| HID0 (1008) | kept; the two bits that invalidate the caches are 0 again at once |
| HID1 (1009) | the clock's configuration, 0x80000000: only the five highest bits are kept |
| HID2 (920) | a field of the context. The length of the DMA queue in it is always 0 |
| HID4 (1011) | kept; 0x83900000 at the start on the Wii |
| L2CR (1017) | kept; its lowest bit, an invalidation that is still going on, is always 0 |
| WPAR (921) | 0x0C008000. The bit that says that bytes wait is always 0; a write drops the rest that waits in the pipe. Another address is named in the log and has no effect |
| DMAU, DMAL (922, 923) | a write to DMAL with its trigger copies between memory and the locked cache at once |
| THRM1 to THRM3 (1020 to 1022) | a sensor that always says 40 degrees |
| UMMCR0 to UPMC4 (936 to 942), read | the same as 952 to 958 |
| BATs, SDR1, EAR, DSISR, DAR, IABR, DABR, ICTC, performance counters, the chip's number (924 to 926) | keep what is written and do nothing. BAT0 and BAT1 (on the Wii also 4 and 5) begin as the SDK sets them |
| any other | the same, and it is named in the log |

`sc` does nothing: the SDK uses it as a barrier. `rfi` returns when SRR0 is LR, and calls the function at SRR0 otherwise, also by its physical address: this is how the SDK runs something with
translation off. A trap is named in the log, and the program goes on.

## Where it differs from the console

* An interrupt waits for a backward branch, `mtmsr` or `wait()`. Long code without a loop is not interrupted.
* The exception vectors do not exist in memory. The number of the next instruction is not known: SRR0 in a saved context is LR. Floating-point registers are not written into it, and the
  bridge does not read it back: a handler that changes the registers in the context changes nothing.
* The locked cache is always there, whether it is locked or not, and its DMA takes no time. Memory is never behind what a cache holds, so a forgotten flush does no harm.
* Translation is fixed: changes of the BATs, or a program that turns translation off, move nothing.
* The performance counters do not count.
* Two guests in one process would share their saved contexts, which `ppc::ppc_save` knows by guest address alone: run one at a time.

## For the guest's threads

`guest_impl.hpp` has the class `Threads`: `lock` and `reschedule` around a handler, `polled` at every look, `leave` when the program is to end. An interrupted function is a saved context like
one of OSSaveContext, under the same address, so `ppc::ppc_resume` goes on with it, from whichever thread. Whoever does that in the middle of an exception calls `exception_left()` first.

## Missing

* `bind_symbols` knows no name and `add_relocatable` only writes a line to the log, until package dol-threads has put its files in their place. A program that uses threads needs both.
* Homebrew made with libogc has its tables of handlers elsewhere: its interrupts are not served.
* Exceptions other than interrupts and the decrementer: a wrong address below 0xC0000000 ends in the host's own fault, not in the program's error handler.
* Memory that a development console has above the given size is not mirrored; `memory1` and `memory2` can be made larger.
* The hash of the recompiled code is not compared with the program that was loaded: the module of each console has both.
* Nothing here has run a real game yet.

## Tests

`tests/legacy/dol/bridge`:

| Test | What it checks |
|---|---|
| `bus` | shared and overlapping devices, 20 rounds of random ones against a plain list; widths; the second views of memory and their ends; the pipe's bytes |
| `machine` | creation, special registers, the locked cache; replacements, `rfi`; both clocks, events, the decrementer, start and stop from the guest and from another thread; every interrupt number and their order, masks, missing handlers, all registers after a handler, no nesting; what the threads' package relies on, with two stacks that interrupt one another a hundred times |
| `reach`, `reach_passes` | recompiled: a byte through both views, register accesses with their width, 64 bytes to the pipe by stores that the recompiler recognises and by others, the locked cache, the time base |
| `taken`, `taken_passes` | recompiled, with handlers in recompiled code: only with EE, at a loop's edge, a spinning loop that the handler ends (both clocks), code with numbers in every register interrupted at each look, never one inside another, the decrementer, `stop()` in a loop without end |

The `_passes` ones are the same guests with registers in locals.

All of them, and `contract`, pass in CI (`legacy-ppc`) on Linux x64, Windows x64 and Linux ARM64, and on Linux x64 with this module alone. For Android ARM64 the module is compiled
there, without tests.
