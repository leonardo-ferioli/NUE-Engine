# The devices on the processor's chip

Part of `nue_legacy_dreamcast_system`. `system::OnChip` ([onchip.hpp](../../../../../include/nue_legacy/dreamcast/system/onchip.hpp)) has the registers from 0xFF000000 up, and the same ones seen at 0x1F000000: timers, the DMA controller, the serial port, the watchdog,
the levels of the interrupts, the control register of the caches, and the pins that tell which cable the picture goes out by. `system::Interrupts` ([interrupts.hpp](../../../../../include/nue_legacy/dreamcast/system/interrupts.hpp)) puts its interrupts together with
Holly's and is the machine's `sh::InterruptController`.

Nothing counts here. A timer, a transfer or the watchdog is known at one moment and is worked out from guest time when somebody looks; the clock gets an event only for what happens by itself. `OnChip` knows no other module: it reaches memory and
devices through `machine::Bus`, and what else has to know something is told by three functions that whoever builds the console connects (caches, store queues, a reset by the watchdog).

| File | What is in it |
|---|---|
| `registers` | the table: address, width, bits that a program can change, value at the start, name; and what the log says about a register that nobody knows or that does nothing |
| `part.hpp` | what every part has: the bus, the registers, a line that follows its flag |
| `onchip` | which part answers where, and accesses that are narrower than the register |
| `processor` | caches, store queues, address translation |
| `performance` | the two counters for measuring |
| `refresh`, `pins` | the parts of the bus controller that a program notices |
| `clocks`, `watchdog` | clocks and sleeping; the watchdog |
| `timers` | the three timers |
| `dma` | the four channels |
| `serial` | the serial port with queues |
| `interrupt_levels`, `interrupts` | the levels, the order, the codes; both halves of the console together |

## What it covers

| | |
|---|---|
| **Implemented** | |
| TRA, EXPEVT, INTEVT | can be read and written. The bridge writes the first two when a `trapa` enters the program's handler, `Interrupts::accepted` the third |
| CCR | `on_cache_control` hears of each write. The two bits that empty a cache read as 0; the one for instructions is `Bus::wrote_code` for all of main memory, because the program does not say where its new code is |
| QACR0, QACR1 | `on_queue_target` |
| PVR, PRR | 0x040205C1 and 0 |
| PMCR1, PMCR2, PMCTR1, PMCTR2 | time (event 0x23), in processor cycles or in 24ths of a cycle of the bus, 48 bits. That is the one that programs use as a clock |
| RTCSR, RTCNT, RTCOR, RFCR | counted from time, with their flags and the patterns that open them |
| PCTRA, PDTRA | the cable (pins 8 and 9), the two pins that are tied together on the board (0 and 1), outputs |
| SAR, DAR, DMATCR, CHCR 0 to 3, DMAOR | copies in units of 1, 2, 4, 8 and 32 bytes, each address up, down or fixed, on any channel; stopped in the middle and going on; the end interrupt; an address that does not fit the unit (AE, code 0x6C0); bytes to and from the serial port (RS 10 and 11). Registers that are read in the middle say how far it is, and the bytes agree with them |
| channel 2 | `DmaChannel2` for Holly: open, where from, over |
| TSTR, TCOR, TCNT, TCR 0 to 2 | all five clocks (4 to 1024 cycles of 50 MHz), start and stop, underflow, reload, flag, interrupt |
| WTCNT, WTCSR | all eight clocks; as an interval timer with its interrupt, as a watchdog with `on_watchdog_reset` |
| IPRA, IPRB, IPRC | a level that lets in something that waits calls `Clock::attention` |
| SCSMR2, SCBRR2, SCSCR2, SCFTDR2, SCFSR2, SCFRDR2, SCFCR2, SCFDR2, SCSPTR2, SCLSR2 | a `machine::SerialPort`: two queues of 16 bytes, each byte takes the time of its bits, the eight marks, the four interrupts, a byte that is lost, the end of a silence (DR), flow control by itself or by the program, the port that listens to itself. With nothing plugged in the text goes to the log, line by line |
| **Accepted, and without effect** (kept, and in the log once, at level info) | |
| BASRA, BASRB, BARA to BRCR | breakpoints: none ever happens |
| BCR1, BCR2, WCR1 to 3, MCR, PCR, PCTRB, PDTRB, GPIOIC | how memory is connected, its waits, port B, interrupts by pins. Accesses to memory cost no time of their own here |
| STBCR2, TOCR | a pin that shows the sleep; a pin of the timers |
| R64CNT to RCR2 | the clock with a battery: it has no crystal on this console, and stands. The console's clock is the one beside the sound chip (`holly_clock.hpp`) |
| SCSMR1 to SCSPTR1 | the port without queues: always ready to send, and nothing comes |
| SDIR, SDDR | for a debugger |
| the modes of the memory chips (0xFF900000 to 0xFF97FFFF) | the address is the value |
| PTEH, PTEL, PTEA, TTB, TEA | kept without a word: programs use some of them as memory that is quick to reach |
| **Asked for, and refused** (a warning, once) | |
| MMUCR.AT | the translation of addresses. There is none: addresses mean what they mean without it |
| other events of PMCR | cache misses, instructions and so on: the counter stays |
| an interrupt when memory is refreshed (RCMI, ROVI) | |
| FRQCR, STBCR | other speeds than 200, 100 and 50 MHz; parts that stand still; a sleep without clocks. Time goes on as before |
| a timer that counts a pin or the RTC's clock, or keeps its value for a pin | it stands; nothing is connected |
| ICR.IRLM | the wires from Holly as four single lines |
| a channel other than 2 that waits for a request from outside, or for a timer's pin | nobody asks on this console |
| the speed of the serial port from a pin | it goes on at its own |
| **Missing** | |
| errors on the serial line (ER, FER, PER, BRK) | the flags are there and stay 0: `machine::SerialEnd` gives whole bytes |
| the interrupt that cannot be masked (NMI) | nothing on a sold console makes one, except a debugger |
| channels that compete for the bus | each has all the time it needs, and the processor loses none |

An address without a register reads as 0 and is written to the log once for reads and once for writes, at most `OnChipSettings::report_limit` of them.

## How it begins

There is no boot ROM here, so `OnChip` begins (and `reset()` goes back to) what the ROM leaves for a program where somebody has written that down, and with the values after switching on elsewhere.

| | Value | From |
|---|---|---|
| CHCR2, DMAOR | 0x1201, 0x8201 | KallistiOS and buhman/dreamcast write the same before each transfer; Holly refuses channel 2 without it |
| QACR0, QACR1 | 0x10 | the tile accelerator |
| PCTRA | 0x000A03F0 | the cable's pins as inputs without a resistor, as libraries set them |
| RCR2, MCR, RTCSR, RTCOR | 0x09, 0xC0091224, 0x10, 0x5E | Deecy |
| FRQCR | 0x0E0A | the definition of its bits for 200, 100 and 50 MHz |
| TCOR, TCNT, SCBRR2, SCFSR2, SCSSR1, BCR2, WCR | 0xFFFFFFFF, 0xFFFFFFFF, 0xFF, 0x60, 0x84, 0x3FFC, all waits | after switching on |

## Time

| | |
|---|---|
| timers, refresh, watchdog | one divider for all, which never stops: a count comes when guest time passes a multiple of the period, whenever the timer was started. A program that starts one in the middle of a count gets its first one earlier, by less than a period |
| a unit of a transfer | read and written, each an access of `dma_access` cycles and `dma_beat` more for every eight bytes after the first: 32 cycles for units of up to 8 bytes, 44 for 32 bytes, which is 145 MB/s. **This is an estimate of ours**, not a measurement; it depends on what is at both ends, which nobody has written down. Both 0: at once |
| a byte on the serial line | its bits (one before, 7 or 8, parity, one or two behind) at 50 MHz / (32 * (SCBRR2 + 1) * 4^CKS) |
| a silence (DR) | 15 bits after the last byte |

## Where it differs from the console, and why

- **Nothing is cached**, so a program that reads memory before it has emptied its cache sees the bytes of a transfer where the console would show it the old ones.
- **A transfer shows its bytes when somebody looks at its registers, and at its end**, not one after the other. A program that watches the last word of a copy in memory, and not CHCR or DMATCR, sees all of it come at once, at the right time.
- **An 8 or 32 byte unit reaches a device as words of four bytes**, or as one block when the device takes blocks. Units of 1, 2 and 4 bytes arrive as they are.
- **A copy to a place just behind its source** repeats what it has written itself, as units do on the console; that is how libraries fill memory. It is moved unit by unit; all others by the page.
- **Interrupts of the same level** go in the hardware manual's order: DMA channels 0 to 3, the wrong address, timers 0 to 2, serial error, receive, break, send, watchdog; and Holly's before all of them. flycast goes the other way round in its table; Deecy and MAME go this way.
- **RTCNT begins again after RTCOR + 1 counts.** Whether the count that matches lasts as long as the others is written down nowhere we could read; the difference is one in 95.
- **Pins 0 and 1 of port A read 3 when both are inputs with a resistor.** That follows from the wire between them, and MAME says the same; flycast answers 0 for a control register that ends in 0, which only shows before a program has set it. All other combinations that the boot ROM tries give the same with all three.
- **The other pins of port A read as 0** as inputs: what they are connected to is not known.
- **The queues of the serial port hold 16 bytes, and the wire one more.** TEND goes up when the last bit is over, not when the last byte leaves the queue.
- **A watchdog that runs out needs somebody who resets the console.** Without `on_watchdog_reset` the log says it, and the program goes on.
- **`sleep` with STBY** (STBCR bit 7) is the usual sleep: the timers go on.

## Tests

`nue_test_legacy_dreamcast_system_onchip_*` and `nue_test_legacy_dreamcast_system_interrupts`, on a bus of their own with 16 MiB of memory whose lines go through the real `Interrupts`, with a part of the test in Holly's place. No expected value was taken from what the code
gave.

| Test | What it checks, and where its truth comes from |
|---|---|
| `onchip_timers` | each timer with each clock, begun in the middle of a count, against a division made by the test; many rounds against a model that takes one step at a time; the flag; the moment of the interrupt, and that the next one waits for the flag; a read before the event was run; stop, start, another clock in the middle; a loop that polls |
| `onchip_dma` | the 45 combinations of unit and directions against a model that moves a byte at a time: all 16 MiB, registers, the moment of the end, what is told of new code; half-way, stopped and going on; the end interrupt on each channel; a copy behind its source; the width that a device sees; addresses that do not fit; who never asks; channel 2 as Holly sees it |
| `onchip_serial` | speeds from the formula; each byte's moment; full queues; the eight marks; each flag and interrupt, and how it goes away; lost bytes; flow control; the port that listens to itself; lines in the log; both directions by DMA; two chips on one cable. The loops of `scif_init`, `scif_write` and `scif_flush` of KallistiOS are written again here |
| `onchip_watchdog` | the eight clocks, whose periods KallistiOS measured; patterns; a program that writes it back in time, and one that forgets |
| `onchip_processor` | registers that are kept, told on, shown, refused or unknown, and what the log says, once; the cable as KallistiOS asks for it; the tied pins; refresh and measuring against counts made by the test |
| `interrupts` | each line at each of the 15 levels; order between levels and at the same one; against Holly's; a write to IPRA that lets something in; INTEVT. Codes and places are those of KallistiOS |
| `onchip_machine` | in the real `dreamcast::Machine`, with code in the form that the recompiler writes: 25 interrupts of a timer, each at its cycle; a loop that waits for a flag; a level that the program opens; `sleep` until a copy is there; `trapa`; the cache as memory; the store queues' target; new code found after a transfer and after an emptied cache. Skipped (77) when the host does not give 4 GiB of address space |

No program of the console has run with it yet: nothing here says how a game takes the times of the DMA controller.

## Origin

All code here is our own. Nothing was copied.

| Source | Licence | What was taken from it |
|---|---|---|
| [KallistiOS](https://github.com/KallistiOS/KallistiOS) `2c959905c17a4185189a65256724426d09e07b33` | KOS licence (the text of BSD-3-Clause) | facts: names, codes and levels (`arch/irq.h`), how timers, serial port, DMA channels, watchdog and counters are used (`arch/timer.h`, `dc/scif.h`, `dc/dmac.h`, `dc/wdt.h`, `dc/perfctr.h`), the watchdog's periods, how the cable is asked for |
| [flycast](https://github.com/flyinghead/flycast) `b515623` | GPL-2.0 | read for behaviour only: the pins of port A, how flags clear |
| [MAME](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/devices/cpu/sh/sh4{comn,dmac,tmu}.cpp` | BSD-3-Clause | facts: how an underflow reloads, sizes and directions of the DMA controller |
| the same, `src/mame/sega/dccons.cpp` | LGPL-2.1+ | read for behaviour only: that two pins of port A are tied together |
| [Deecy](https://github.com/Senryoku/Deecy) `13f9a947ab7a8b4ec4b1df0c856950e436a7cc11` | MIT | facts: values of registers at the start, the order of interrupts at the same level |
| [buhman/dreamcast](https://github.com/buhman/dreamcast) `c19821f46a757537ada7c97e0ce4dc10f3cdeb48` | MIT | facts: names, addresses and bits of the registers, the serial port by DMA |
