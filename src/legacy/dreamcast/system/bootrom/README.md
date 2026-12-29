# The services of the boot ROM

`system::BootRom` ([bootrom.hpp](../../../../../include/nue_legacy/dreamcast/system/bootrom.hpp)): what a program finds behind the six vectors in low memory, the work area around them, and the few words of the ROM itself that programs read. Nothing of the ROM is needed, and nothing of it is here.
A program reads its files through it: the driver for the disc lives in the ROM, not in the program. The disc itself and its time are [../gdrom](../gdrom/README.md), the settings [../flash](../flash/README.md).

| File | What is in it |
|---|---|
| `disc_services` | the protocol: one request at a time, its number, what each question is answered, giving up. It knows no processor |
| `disc_reading` | whole reads and streams, piece by piece, with their time and their interrupts |
| `disc_commands` | the commands that are over at once |
| `calls_disc` | the vectors at 0x8C0000BC and 0x8C0000C0: registers and guest memory, the program's functions that are called, the groups that a program adds |
| `calls` | the other vectors: what the console is, the font, the flash memory, leaving |
| `work_area` | low memory: vectors, the console's number, known words, the sum that has to come out |
| `rom_words` | the ROM's range as a device: three words and the font |
| `parts.hpp`, `bootrom.cpp` | what the host functions share; how all of it gets into a machine |

## The functions

| Vector | Number in | Functions |
|---|---|---|
| 0x8C0000B0 | r7 | 0 writes the console's number, properties and settings to 0x8C000068 again; 2 a picture of the ROM; 3 where the number is |
| 0x8C0000B4 | r1 | 0 where the font is (0xA0100020); 1 takes it, -1 when somebody has it; 2 gives it back |
| 0x8C0000B8 | r7 | 0 a partition's place and size; 1 read, 2 write: the number of bytes, or -1; 3 erase |
| 0x8C0000BC, 0x8C0000C0 | r6 the group, r7 | group 0 the disc, below; group -1: 0 puts the vectors back, 1 gives a group of 1 to 7 a function of the program |
| 0x8C0000E0 | r4 | -1 reset, 1 menu, 3 menu for music: `on_exit`, or the machine stops; 0 the grey of the ROM's own picture; 2 reads the disc's description again, -1 without a disc |

A number that nobody knows is answered with -1, and the log names it once with its caller. `unknown_calls` counts them.

## The disc

| r7 | | |
|---|---|---|
| 0 | send | r4 the command, r5 its words. A number for it; 0 while there is another request, also one whose end nobody has asked for yet |
| 1 | check | r4 the number, r5 four words: kind of error, error, bytes so far, 1 while a transfer is awaited. 1 it works, 3 it streams, 2 done, -1 failed, 0 no such request. The end is told once |
| 2 | work | begins what was sent, and moves the pieces that the processor reads. Without it nothing happens |
| 3, 9 | init, reset | everything is forgotten: requests, callbacks, sizes of sectors, music |
| 4 | the drive | r4 two words: state (0 busy, 1 paused, 2 standing still, 3 playing, 4 seeking, 5 scanning, 6 open, 7 empty, 8 trying again, 9 error) and type (0, 0x10, 0x20, 0x80) |
| 5 | a transfer has ended | r4 a function, r5 its argument: takes Holly's flag away and calls the function, once for each piece that has come |
| 6, 12 | the next piece | r4 the number, r5 address and bytes. By a transfer, or read by the processor |
| 7, 13 | how is the piece | 1 on its way, 0 there; r5 gets the bytes that are left of the stream |
| 8 | give up | the transfer ends without an interrupt, and the place is free at once |
| 10 | sectors | whole (2352), without the synchronisation (2340), and the parts of 2336, 2324 and 2048 bytes |
| 11 | who is called | for pieces that the processor reads: after each one but the last, from inside of "work" |

| Command | | Command | |
|---|---|---|---|
| 2 | the disc's licence: there is nothing to check | 26 | open the lid: `GdDrive::on_open_request` |
| 16, 17 | read, by the processor or by a transfer with its interrupt | 27 | seek |
| 18, 19 | contents of an area | 28, 38 | stream by transfers |
| 20, 21 | play tracks, play sectors | 37, 39 | stream that the processor reads |
| 22, 23 | pause, go on | 30, 31 | the drive's mode: kept and given back |
| 24 | the drive as new | 32, 33 | scan, stop |
| 25, 29 | nothing | 34, 35, 36, 40 | subcode, sessions, what plays and where, version |

A command that needs the disc fails once with 6, 0x28 after the lid was closed, with 2, 0x3A without a disc, and waits while the disc gets up to speed. The other errors are the drive's: 3, 0x11 a sector that cannot be read (what was in front of it is in memory), 5, 0x21 a place that the disc does not
have, 5, 0x64 music where data was wanted or the other way round, 5, 0x24 a parameter that makes no sense, 5, 0x20 a command that nobody knows.

What comes to memory is told with `Bus::wrote_code`: files with code are read this way.

## Missing

| | |
|---|---|
| command 4, a packet of the program's own | nobody has written down how its parameters lie. It fails with 5, 0x20, and the log says that a program sent it. The drive's registers take any packet |
| the letters | the ROM's font belongs to the console's maker. `set_font` takes one in the same order: 288 narrow letters of 36 bytes, 7078 wide ones of 72 bytes, 129 pictures of 128 bytes. **Without it every letter is blank** |
| the ten pictures of the ROM (0x8C0000B0, 2) | the same: they are blank, 704 zeros |

## Where it differs from the console, and why

- **Low memory has no code of the ROM in it.** The addresses of the vectors are the console's own, because there are programs that jump to one without looking. Everything that is not known is 0xFF. One program makes a sum over parts of the ROM's state and compares it with a constant: 98 halfwords at 0x8C003174 are
  whatever makes it come out.
- **A CD whose description says "GD-ROM"** is told to be one, and its last session is the second area (`gd_rom_by_description`): that is how CDs that were made from GD-ROMs work in flycast. On a console such a CD brings its own way around the question.
- **After giving up**, the next command can be sent at once, and whoever asks for the old number first hears "done". Sources differ, and libraries do both.
- **A flash read answers the number of bytes** (Deecy, after a description of the ROM; flycast says 0). KallistiOS only looks for a negative number.
- **A stream that the processor reads** says 1 while a piece is on its way, as flycast does for a program that needs it, and 3 once more after the last one.

Not certain, for want of a source: the two parameters of 32 (taken as direction and speed), the second and third word of 36 (track; control, address and place), the six bytes of 35 (state, 0, number, place: as the drive's packet has them), and what the program hears while music without an end plays (15 repeats).

## Time

A request takes what the drive takes; `GdDriveSettings::instant` makes it over within "work". Long reads come in pieces of eight sectors (`sectors_at_once`), and the third word of "check" counts them. Each call of the disc's functions costs 500 cycles of the processor (`cycles_a_call`): an estimate, not measured.

## Tests

| Test | What it checks | Where its truth comes from |
|---|---|---|
| `bootrom_protocol` | numbers, one request at a time, every answer and how often it comes, wrong numbers, giving up in each state, reset, a new disc, no disc, the lid during a read | what katana's notes and flycast say of the protocol, KallistiOS as the one who asks |
| `bootrom_reading` | whole reads and streams to the cycle, pieces that end inside of a sector, sizes of sectors, bad sectors, who is called and how often, the cache as memory | bytes of the test's disc; times counted by hand |
| `bootrom_commands` | each command that is over at once, and how many words it has | words worked out by hand; for the subcode, the drive's own test |
| `bootrom_work_area` | low memory, and the sum | the values of the research; the sum written out as the program makes it |
| `bootrom_machine` | a program in generated code that only knows the vectors reads a file, run in pieces; each vector through `Machine::call`; guest functions that are called back and ask for the next piece themselves; groups of the program's own; the three ways out; the ROM's words; a second program | the same |

## Origin

Nothing was brought. Facts and behaviour were read in:

| Source | Licence | What was learned |
|---|---|---|
| [KallistiOS](https://github.com/KallistiOS/KallistiOS) `2c959905c17a4185189a65256724426d09e07b33`, `hardware/syscalls.c`, `dc/syscalls.h`, `hardware/cdrom.c`, `dc/biosfont.h` | the project's own, a BSD text of three clauses | vectors, numbers of functions and commands, parameters, answers; the order of the font; how a library uses all of it |
| [flycast](https://github.com/flyinghead/flycast) `b515623`, `core/reios` | GPL-2.0: behaviour only, no line of it | the answers in each state, streams, CDs from GD-ROMs, the work area, the words of the ROM, the version, which parts the sum goes over |
| [Deecy](https://github.com/Senryoku/Deecy) `13f9a947ab7a8b4ec4b1df0c856950e436a7cc11`, `syscall.zig`, `gdrom_hle.zig`, `dreamcast.zig` | MIT | words of low memory, what the flash calls answer |
| [katana-recomp](https://github.com/CodaLilitari/katana-recomp) `ded8f8b9b6e783b43e2337fc9ee16ad482dafffe`, `docs/gdrom.md` | Apache-2.0 with an addendum: read, nothing taken | that a result stays until it was asked for, and that a second request is refused until then |
