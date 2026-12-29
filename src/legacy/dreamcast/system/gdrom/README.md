# The disc drive

`system::GdDrive` ([gdrom.hpp](../../../../../include/nue_legacy/dreamcast/system/gdrom.hpp)): the disc and the lid, how long reading takes, music, and the registers at 0x005F7000. The disc itself is a `GdDisc`, which [dreamcast/loader](../../loader/README.md) opens. Nearly every
program uses the drive through the services of the boot ROM ([../bootrom](../bootrom/README.md)); both work on the same mechanism.

| File | What is in it |
|---|---|
| `sector.hpp` | addresses in minutes, BCD, which bytes of a sector a read gives, what the drive says when something is wrong |
| `layout` | table of contents, sessions, which track has a sector, the type of the disc |
| `read_ahead` | when a sector is there |
| `audio` | what is played, where it is by the clock, samples for the sound chip |
| `unit` | the mechanism: disc, lid, turning, reading, music, seeking, scanning. It does not know who gives the orders |
| `packets`, `subcode`, `security` | the packet commands and their answers |
| `task_file` | the ATA registers, pieces through the data register, bytes for Holly's transfer |
| `drive` | all of it as one device |

## What it covers

| | |
|---|---|
| **Implemented** | |
| the disc | GD-ROM with both areas, CDs with one or two sessions, music. `set_disc` (there from the start), `open_lid`, `close_lid` with another one: the next command that needs the disc is told once that it was changed |
| reading | data as a file has it (2048 bytes), or the parts of a sector that a command chooses (0 to 2352); a bad sector ends the command after the good ones before it were given |
| music | tracks and stretches, 0 to 14 repeats or for ever, pause, going on, seeking, scanning; what it does (playing, paused, ended, nothing) |
| samples | `CdAudio::cd_samples`, 44100 Hz. Sectors that cannot be read, and data, are silent |
| registers | status and alternate status, device control (no interrupts, reset), error, features, interrupt reason, state and type of the disc, byte count, drive select, data |
| ATA commands | 00, 08 soft reset, 90 diagnostics, A0 packet, A1 identify, EC (refused, with the signature of a device with packets), EF |
| packets | 00 test unit, 10 status, 11 and 12 mode, 13 error, 14 contents, 15 sessions, 16 open, 20 play, 21 seek, 22 scan, 30 and 31 read, 40 subcode, 70 and 71 the check of the disc, 72 and 73 the list of commands |
| transfers | through the data register in pieces, each with its interrupt, as large as the program or the drive's memory allows; or by `GdData::dma_read` |
| **Accepted, and without effect** | |
| the mode | speed, time until it stops, retries: kept and given back. The disc always turns at `GdDriveSettings::rate` and does not stop by itself |
| "set features" | every transfer is as fast as the bus |
| "open" (16) | the console's lid has no motor. `on_open_request` tells the program around |
| **Missing** | |
| channels P and R to W, the number in shops (UPC), the numbers of recordings (ISRC) | no format of disc image has them. The channels are zero; the numbers say that they are not valid |
| a second drive (the slave) | there is none on the console: it reads as 0 |

Unknown commands are refused as the drive does it (5, 20), and the log names each once.

## Time

| | Setting | Default | From |
|---|---|---|---|
| the disc | `rate` | 1.8 MB/s of data | what flycast counts for long reads |
| its memory | `buffer` | 128 KiB | **from memory**: the figure in the drive's published data. No source that was read has it |
| memory to console | `bus_rate` | 13.3 MB/s | an estimate for the 16 bits of the console's bus. Holly's transfer has a rate of its own |
| a seek | `seek_microseconds` | 20 ms | **not measured**: an average of the time for near and far places would be longer. Whoever wants the console's own waits sets more |
| getting up to speed | `spin_up_microseconds` | 1 s | **not measured** |
| music | | 75 sectors a second | the disc's own |

The drive goes on reading while nobody asks, until its memory is full, so a program that reads one piece after the other loses no time. With `instant` nothing but music takes time. Where the music is follows from the clock alone: a run without the files is the same run. The sound chip
takes samples one after the other; when it is more than `sound_slack` samples away from the clock, the music jumps to where it should be.

## Where it differs from the console, and why

- **Holly hears of the drive without the program**: when Holly has asked for more than the disc has brought, the drive raises its line and lowers it in the same moment. On the console a signal of the bus does that, which programs do not see.
- **A seek does not delay music**, only reading. How long the console takes until the first sample is not known.
- **The check of the disc (71)** gives an answer of its own: as long as the drive's, spread in the same way, with nothing in between. For a GD-ROM it names the product, the maker and the console as the disc's first sector does; that these are the texts in the ring is what the names of the fields say, not
  something that was seen.
- **The end of music is told until the next command** (0x13), as flycast and katana do it. Deecy tells it once, as a CD-ROM drive would.
- **The state while it reads** is "playing", as flycast's services tell it.

## Tests

| Test | What it checks | Where its truth comes from |
|---|---|---|
| `gdrom_layout` | contents of both areas and of CDs, sessions, tracks, types, the parts of a sector, the spread answers | words worked out by hand from KallistiOS' macros; ECMA-130 and the CD-ROM XA layout; the way of reading the answer that MAME describes |
| `gdrom_read_ahead` | when sectors are there: in a row, with a full memory, after a seek | counted by hand |
| `gdrom_music` | the place by the clock to the cycle, repeats, pause, the samples and their silence, slack, seeking and scanning, the lid, subcode | 75 sectors and 588 samples (IEC 60908); the check value as a player divides it |
| `gdrom_registers` | every ATA and packet command; pieces and their times; Holly's real transfer with a real drive; bad sectors, the lid during a read, resets, no interrupts | the protocol of ATA/ATAPI; bytes of the test's disc |

## Origin

Nothing was brought. Facts and behaviour were read in:

| Source | Licence | What was learned |
|---|---|---|
| [mamedev/mame](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/devices/bus/ata/gdrom.cpp` | BSD-3-Clause by its header | the packets, the description of the answer to 71 and of 72 and 73. The bytes it has from a drive were not taken |
| [buhman/dreamcast](https://github.com/buhman/dreamcast) `c19821f46a757537ada7c97e0ce4dc10f3cdeb48` | MIT | fields of the packets, bits of the registers |
| [KallistiOS](https://github.com/KallistiOS/KallistiOS) `2c959905c17a4185189a65256724426d09e07b33`, `dc/cdrom.h`, `hardware/cdrom.c` | the project's own, a BSD text of three clauses | words of the contents, states and types, what programs do with them |
| [Deecy](https://github.com/Senryoku/Deecy) `13f9a947ab7a8b4ec4b1df0c856950e436a7cc11`, `gdrom.zig` | MIT | order of states and interrupts |
| [flycast](https://github.com/flyinghead/flycast) `b515623`, `core/hw/gdrom` | GPL-2.0: behaviour only, no line of it | order of states and interrupts, rates, subcode |
