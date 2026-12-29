# The system bus: interrupts and transfers

Two devices of `nue_legacy_dreamcast_system`. `system::Holly` ([holly.hpp](../../../../../include/nue_legacy/dreamcast/system/holly.hpp)) has the registers from 0x005F6800 to 0x005F7CFF, except the ones of the disc drive in the middle (0x005F7000 to 0x005F70FF, `gdrom`):
what has happened, what the program wants to be interrupted for, and the transfers that go on while the program does something else. `system::SoundChipClock` ([holly_clock.hpp](../../../../../include/nue_legacy/dreamcast/system/holly_clock.hpp)) is the clock at 0x00710000.

Holly knows addresses and no device. Bytes go through `machine::Bus::read_block` and `write_block`; what is at the other end is decided by the console's map. It is an `InterruptPart` for the lines 0 to 95: the controller that puts it together with the devices on the
processor's chip is `onchip/interrupts.hpp`.

| File | What is in it |
|---|---|
| `registers` | the table: name, bits that a program can change, value at the start, and what the log says about a register that nobody knows |
| `events` | the three status registers, the nine masks, the level and code for the processor |
| `flow` | the time a transfer takes: how much has moved at a moment, pieces, pauses, a source that has less than was asked for |
| `transfer` | copying between two addresses, and the four windows of memory that the program opens |
| `channel2`, `sort`, `maple`, `disc`, `g2`, `power_vr` | one transfer each |
| `holly` | which address belongs to which part |
| `clock` | the clock beside the sound chip |

## What it covers

| | |
|---|---|
| **Interrupts: implemented** | |
| SB_ISTNRM, SB_ISTEXT, SB_ISTERR | the 22 events, 4 external lines and 30 errors. Writing ones clears the first and the last. An external line ends when its device lowers it, and not before. Bits 30 and 31 of the first say that there is something in the other two |
| SB_IML2.., SB_IML4.., SB_IML6.. | level 2 (code 0x3A0), 4 (0x360), 6 (0x320), the highest first. A mask that opens something that waits calls `Clock::attention` |
| **Transfers: implemented** | |
| channel 2 (SB_C2D*) | to the tile accelerator, the picture converter, and video memory in either order (SB_LMMODE0 and 1). Refused, with nothing at the end, while `DmaChannel2::open()` is false. Writing 0 to SB_C2DST stops it |
| sorted lists (SB_SD*) | tables of 16 and 32 bits, links as they are and times 32, SB_SDDIV |
| controllers (SB_M*) | frames, the patterns for the light gun, for reset and for nothing, both orders of bytes, a port where nobody answers; started by the program or by the end of the vertical blank, each time or only when it is allowed again (SB_MSYS bit 12, SB_MSHTCL) |
| disc (SB_GD*) | into memory, in as many pieces as the drive has |
| G2 (SB_AD*, SB_E1*, SB_E2*, SB_DD*) | four channels, both directions, suspended and going on, started by the program or by an event (SB_G2DTNRM, SB_G2DTEXT) |
| PowerVR2 (SB_PD*) | both directions, started by the program or by an event (SB_PDTNRM, SB_PDTEXT) |
| registers that count | SB_C2DLEN, SB_C2DSTAT of textures, SB_GDSTARD, SB_GDLEND, SB_ADSTAGD and its eleven brothers, SB_PDSTAPD, SB_PDSTARD, SB_PDLEND: always what has moved until now |
| windows (SB_MDAPRO, SB_GDAPRO, SB_G2APRO, SB_PDAPRO) | written with their word. A transfer that begins outside does not begin (error "illegal address"); one that leaves goes to the end of the window (error "overrun") and does not say that it is done |
| what came to main memory | told once for each transfer (`Bus::wrote_code`) |
| **Only to be read: implemented** | SB_SBREV 0x0B, SB_FFST 0, SB_TFREM 8, SB_G2ID 0x12, SB_G1SYSM (a setting), SB_MST 0xFF |
| SB_SFRES | with 0x7611 it calls `Holly::on_reset` |
| **Clock: implemented** | seconds since 1950 in two halves, the lock that a program opens and that the high half closes, the host's local time or a fixed one at the start; guest time moves it |
| **Accepted, and without effect** | |
| priorities and waits of the bus | SB_DBREQM, SB_BAVLWC, SB_C2DPRYC, SB_C2DMAXL, SB_RBSPLT, 68A4, 68AC |
| timing of the disc's and the expansion port's bus | SB_G1RRC to SB_G1GDWC, SB_G1CRDYC, SB_G2DSTO, SB_G2TRTO, SB_G2MDMTO, SB_G2MDMW, 78A0 to 78B8 |
| 74E4 | the boot ROM opens the disc drive with it |
| bit 0 of SB_ADTSEL | lets a pin of the device hold the transfer up. Here a device is always ready |
| bits 3 to 0 of SB_MSYS | a wait of some microseconds between the blank and the first frame |
| the reset pattern | takes its time on the wires. `MapleBus` has no word for it |
| **Missing** | |
| a transfer to the disc drive | SB_GDDIR 0: refused, with a line in the log. No program that runs on a sold console has something to write to |
| errors that nobody makes | the queue of the tile accelerator is never full, G2 never waits too long, a program that reads the ROM during a transfer is not caught (bits 5, 10, 11, 14, 23 to 27 and 31 of SB_ISTERR are only set when somebody raises them) |
| recognising devices (SB_MRXDBD as the end of a buffer), SB_MST | they show addresses, and lines at rest; no program is known that reads them |

Accepted registers are written to the log once, at level info. An address that is in neither list is written once for reads and once for writes, as a warning, and reads as 0.

## Time

Every transfer has a rate in `HollyRates`; one is over when the time for its last byte is. The numbers can be changed when Holly is made, 0 means at once.

| Transfer | Rate | From |
|---|---|---|
| channel 2, sorted lists, PowerVR2 | 800 MB/s | the bus: 64 bits at 100 MHz. MAME counts four bytes for each processor cycle, which is the same; Deecy takes 1 GB/s for sorted lists |
| disc | 25 MB/s | what flycast found that the bus may give before a program that waits for the drive goes wrong. How fast the disc turns, the drive says: it only gives what it has read |
| sound | 11.3 MB/s | a limit that was reported, as noted in MAME |
| expansion port | 25 MB/s | the same notes say 24 to 26 |
| to a controller | 2 Mbit/s, or what SB_MSYS says | the hardware's own number |
| from a controller | 740 kbit/s | what a logic analyser saw, as noted in flycast |
| nobody answers | the count in SB_MSYS, in steps of 20 ns | **not certain**: 20 ns make round times of the two values that programs use (15000 is 0.3 ms, 50000 is 1 ms) |

Bytes move in pieces of at most `HollySettings::piece`, 16 KiB, each at the moment when there was time for it. Between two pieces nothing is visible in memory; a register that is read brings the bytes up to date first, so that both always agree.

## Where it differs from the console, and why

- **The windows are open at the start** (0x7F: all of the area for main memory). A console that is switched on allows nothing, and its boot ROM opens them; there is no boot ROM here. `HollySettings::open_memory = 0x7F00` is the console without it.
- **An answer of a controller that has nowhere to go is dropped, and the list goes on.** The error is raised as on the console. Whether the console stops there is not known; stopping would leave a program that made one mistake waiting for ever.
- **Textures of channel 2 go to video memory (0x04000000, 0x05000000) and not to 0x11000000 and 0x13000000**, because SB_LMMODE0 and 1, which choose the order, are here. Whoever takes writes of the processor to these two addresses asks `Holly::texture_in_frame_order`.
- **Sorted lists**: a table or a block outside of main memory stops them with bit 28 of the errors. Lists in a ring never end, as on the console; each piece takes its time, so the program goes on.
- **SB_SDSTAW moves on by whole blocks of 32 bytes.** Emulators do not agree here: flycast adds 32 whatever was read, Deecy the bytes that were read. For tables of one block all three are the same.
- **A list that is started by the blank while the one before still runs** is not started, and line 13 (`kMapleVBlankOver`) says so. The name of the event is all that is known about it.
- **A second start** of a transfer that runs is ignored, and so is the program's start of one that waits for an event. The first kind is what emulators do, too; the second follows the documents, while flycast starts it.
- **The light gun keeps the wires until the end of the vertical blank**, and the list ends then; that is flycast's rule. It gives them back at the same moment (`MapleBus::light_gun`).

## Tests

`nue_test_legacy_dreamcast_system_holly_*`, with a bus of their own whose lines come back to Holly, and recorders at the other end of the transfers. The tests choose rates of one byte for each cycle, so the expected times are lengths.

| Test | What it checks, and where its truth comes from |
|---|---|
| `holly_interrupts` | each of the 56 lines at each of the three levels, one that is closed at one level and open at another, what clears what, external lines that stay up, bits 30 and 31, attention. Bits, levels and codes are written out from KallistiOS |
| `holly_registers` | the values that programs ask for, the bits that 20 registers keep, narrow accesses, the log's one line for each unknown register, the reset. Values on which emulators agree |
| `holly_flow` | the pace of a transfer against sums made by hand: moments, rates that do not divide, a pause, a source that has less, or gets more while it is asked; looking all the time changes nothing |
| `holly_channel2` | the three doors, both orders of textures, the end of video memory and of main memory, counting registers, refused, stopped, started twice, 16 MiB. The bytes are compared with what the test put in memory |
| `holly_sort` | tables of both widths, links of both kinds, an empty list, the longest block, a ring, an address where nothing is. The order is laid out by the test |
| `holly_maple` | a request and its answer, a list with five entries of one word after a request, nobody there, the other order of bytes, speeds, started by the blank, longer than a picture, the light gun, windows, switched off in the middle. Times are counted from the bits on the wires |
| `holly_disc` | sectors, a transfer in three pieces, a drive that is late, switched off, refused, windows, odd lengths |
| `holly_g2` | both directions, all four side by side, suspended before and after the start, started by an event, piece after piece, switched off, wrong addresses |
| `holly_power_vr` | a palette, a picture back to memory, started by an event, switched off, wrong addresses |
| `holly_clock` | seconds, the lock, the part of a second, how a library sets it, and the host's time against the C library's calendar |
| `holly_machine` | polygons, sound and controllers in the real `dreamcast::Machine`: addresses as programs write them, lines through the machine; and a transfer of channel 2 with the real `OnChip` and `Interrupts`, from the registers of both to INTEVT. Skipped (77) when the host does not give 4 GiB of address space |

No program of the console has run with it yet: nothing here says how a game takes these times.

## Origin

All code here is our own. Nothing was copied.

| Source | Licence | What was taken from it |
|---|---|---|
| [KallistiOS](https://github.com/KallistiOS/KallistiOS) `2c959905c17a4185189a65256724426d09e07b33` | KOS licence (the text of BSD-3-Clause) | facts: the numbers of the events and levels (`dc/asic.h`, `arch/irq.h`), the registers for controllers and for G2 with the values that programs write (`dc/maple.h`, `dc/g2bus.h`, `hardware/g2dma.c`), SB_G1SYSM (`arch/arch.h`), the clock (`hardware/rtc.c`) |
| [flycast](https://github.com/flyinghead/flycast) `b515623` | GPL-2.0 | read for behaviour only: how registers clear, when transfers are refused, sorted lists, rates |
| [MAME](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/mame/sega/{dc,dc_g2if,maple-dc,powervr2}.cpp` | LGPL-2.1+ and BSD-3-Clause, by file | read for behaviour only: the G2 registers, their counters and rates |
| [Deecy](https://github.com/Senryoku/Deecy) `13f9a947ab7a8b4ec4b1df0c856950e436a7cc11` | MIT | facts: values of registers at the start, sorted lists |
| [katana-recomp](https://github.com/CodaLilitari/katana-recomp) `ded8f8b9b6e783b43e2337fc9ee16ad482dafffe` | Apache-2.0, with an addendum of its own | read for behaviour only: its notes about lists for controllers, and which registers of the system bus it answers |
| [buhman/dreamcast](https://github.com/buhman/dreamcast) `c19821f46a757537ada7c97e0ce4dc10f3cdeb48` | MIT | facts: the names and addresses of the registers of the system bus |
