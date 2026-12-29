# legacy_dreamcast_loader: discs and programs of the Dreamcast

From the files that people keep a disc in to a disc as the drive reads it (`dreamcast::GdDisc`), from the disc to the program that `nue_sh_recomp` translates, and, when the translated program starts, the disc's bytes in the guest's memory.

Module `nue_legacy_dreamcast_loader`, option `NUE_WITH_LEGACY_DREAMCAST_LOADER`, tests `nue_test_legacy_dreamcast_loader_*`, tool `nue_dreamcast_program`. Depends on `machine`, `sh` and `disc`; compressed images need the module `chd` as well, in the program
that opens them.

```cpp
std::string error;
std::unique_ptr<GdDisc> disc = open_disc("game.gdi", &error);              // loader/disc.hpp
LoadCheck check;
check.module = &game_module;                                               // what nue_sh_recomp wrote
if (!load(*disc, memory, check, nullptr, &error)) ...                      // loader/program.hpp: another disc is a message, not a crash later
```

```
nue_dreamcast_program game.gdi                                             what the disc says about itself
nue_dreamcast_program game.gdi game.nshp project.toml                      its program, with the files that the project lists
```

One thread at a time reads a disc.

## Files

| Header | What |
|---|---|
| `loader/disc.hpp` | `open_disc`, `disc_from_program`, `disc_from_tracks`, `boot_view` (the disc for `disc::FileSystem`) |
| `loader/boot_info.hpp` | `BootInfo`: the description at the start of the boot area |
| `loader/program.hpp` | the boot file and its order, `make_program`, `add_file`, `load` |
| `loader/chd.hpp` | `from_chd`: a `chd::Image` as a disc. All of it is in the header, so the module does not know `chd` |

| Source | What |
|---|---|
| `tracks` | the only disc there is: tracks with their places, gaps, sectors. Every reader of a format ends here |
| `sector` | where the data are in a sector, its address, whole sectors out of what an image keeps |
| `bytes` | files and memory; names in sheets that are not quite those of the files |
| `sheet`, `gdi`, `cue`, `cdi`, `image` | the formats. `image`: files that say nothing about themselves |
| `program_disc` | a disc around a program that is on none |
| `boot_info`, `boot_file` | the description; the order of a CD's boot file |
| `view`, `from_disc` | the disc for the module `disc`; what reads files with it |
| `program` | programs and memory, without a disc |
| `tools/program.cpp` | the tool, with the project file (toml++) |

## What it covers

| | |
|---|---|
| **Discs: implemented** | |
| GDI | up to 99 tracks, 2048, 2336, 2352 or 2448 bytes a sector, names in quotes or with spaces, two tracks in one file, other folders and capitals than the sheet says |
| CUE with BIN | a file for each track or one for all; the comments that mark the areas of a GD-ROM, and those of sessions (`SESSION`, `LEAD-OUT`, `LEAD-IN`, `PREGAP`), as lengths and as places in one file (`.bin`, `.img`); `PREGAP`, `POSTGAP`, `INDEX 00`; `BINARY`, `MOTOROLA`, `WAVE` with the sound of a CD |
| CDI | versions 2, 3, and 3.5 with 4; sectors of 2048, 2336, 2352 and 2448 bytes |
| CHD | through `loader/chd.hpp`: GD-ROMs with the gap that their images fill, CDs with and without sessions |
| ISO, BIN, IMG of one track | the place of the track is found: from its sectors' addresses, or from the root folder, which holds its own block number. The third track of a GD-ROM alone is a GD-ROM |
| a flat program | a disc is made around it: three tracks, a description, a file system with `1ST_READ.BIN` |
| sectors | data, or whole: what the image does not keep is made (synchronization, address, subheader, the check and the correction). Gaps between tracks of an area are read as silence or as empty sectors |
| sessions of a CD | from the image when it says them, otherwise from the addresses in the sectors, otherwise the last track when it has data; the distance between two is the usual one when nothing says it |
| **Programs: implemented** | |
| description | every field, the peripheral bits, the checksum |
| file system | that of the module `disc`, whose descriptors are looked for behind the boot area; blocks count from the start of the disc |
| boot file | by its name without regard to capitals, put in order when the disc is a CD, its hash |
| `make_program` | the boot file, resident, at 0x8C010000; files of a project at their addresses, or parts of them |
| `load` | the boot area to 0x8C008000, the boot file to 0x8C010000; compared by hash, or with the code of a `CodeModule`; nothing is written when anything is wrong |
| **Accepted and ignored** | |
| the checksum of the description | `checksum_right` says it; the console does not mind either |
| `CATALOG`, `ISRC`, `FLAGS`, titles in a CUE; names and kinds of sessions in a CDI | |
| subcode in an image | left out; `boot_view` makes Q from the tracks |
| **Refused, with a message** | |
| Windows CE discs | recognised by their bit or by `0WINCEOS.BIN`. `read_boot_info` still describes them |
| ELF files | the flat program that `objcopy -O binary` makes is needed |
| MDS, NRG, CCD; MP3, AIFF or FLAC in a CUE | not read |
| damaged and cut images | by the word that is wrong. A sector that cannot be read is false, with one line in the log for each track |

Missing: the start-up code in the boot area is loaded and never run (the game's own code begins at 0x8C010000); the area protection and the pictures in the boot area are not looked at; indexes after 1; the ring between
the two areas of a GD-ROM, which no image has.

A project file:

```toml
name = "game"                 # of the program; without it the title on the disc
boot = "whole"                # only when the boot file is not in the order that the disc's kind asks for: "whole" or "scrambled"
[[file]]
name = "DATA/STAGE1.BIN"      # its path on the disc
address = 0x8C400000          # where the game loads it
section = "stage1"            # its name in the program; without it the file's own
offset = 0                    # the part of the file that goes there, from here,
size = 0                      # so many bytes; 0: to the end
code = true
resident = false              # true: it is there before the program can call it, and nothing takes its place
```

## Where it differs from the console

- **A CD whose boot file was never scrambled is started.** The boot ROM would make noise of it. Images of CDs made from GD-ROMs exist that have it whole, so the literals of its code are counted in both orders: addresses of memory and of the hardware stand
  where the instructions look for them in one of them only. `BootOrder` says it outright.
- **The end of the second area** is 549300 on every GD-ROM, as on the discs themselves, whatever the image has; reading behind the last sector of the last track fails there.
- **Distances between sessions** that an image does not say are taken to be those of the standard: 6750 sectors of lead-out behind the first (2250 behind others), 4500 of lead-in, 150 of pause.
- **Pauses that an image leaves out** belong to the track before them, and are empty sectors of its kind. On a disc the pause before sound is silence.

## Tests

Discs are written by the tests: `loader_disc.hpp` (description, scrambler, tracks), `loader_images.hpp` (GDI, CUE, CDI), `loader_files.hpp` (`DiscWriter`: a disc with files and a program, for the tests of whole programs too). There is noise where a real disc
has Sega's start-up code.

| Test | Checks | Where the expected results come from |
|---|---|---|
| `containers` | one GD-ROM and one CD out of every format and size of sector: tracks, areas, every sector as data and whole, gaps, pauses; sheets written by hand; sound in WAVE and with the high byte first | the bytes that were put in; places from the descriptions of the formats |
| `image` | where a lone track lies; the disc around a program, whose file system is followed by hand; what is refused | ECMA-119 |
| `sector` | made sectors of modes 1 and 2, both forms: address, check, all lines of the correction; sectors whose mode is not the one that the image says | ECMA-130, by the definition in the tests of `chd` |
| `boot_info` | every field, each kind of medium, Windows CE by bit and by name, damaged descriptions | KallistiOS's `makeip`; the CRC's published check value |
| `boot_file` | the order: four worked out by hand, one against a model in Python, sizes up to 5 MiB there and back; when it is undone and when not | the description of the algorithm |
| `program` | sections, views of an address, parts of files, saved and loaded back, each refusal | |
| `load` | the bytes at their addresses and nothing else touched; another program refused by hash, by code, by length | |
| `view` | descriptors behind the boot area, every other sector itself; tracks; Q | worked out by hand |
| `damage` | each message; CDI descriptions with each byte wrong and cut in many places, sheets cut everywhere and with random letters: a message or a disc whose edges can be read | |
| `chd` | a GD-ROM and CDs through `loader/chd.hpp` | the bytes that were put in |
| `moved_files` | a file system moved to the areas of both kinds of disc, with a file in the last track, followed from the descriptor on through the view | an image put together by hand after ECMA-119 |
| `files` | the same boot file out of every image, scrambled on the CDs; files in the last track; a program with its files; refused discs; cut images | the bytes that were put in |
| `tool` | `nue_dreamcast_program` run on a disc, its file loaded back; mistakes in projects | |

`files`, `tool` and the program `nue_dreamcast_program` need `disc::FileSystem`. While the module `disc` has only its headers they are compiled and not linked, and the two tests stand as disabled; the first source in `src/legacy/disc` turns them on
(`CMakeLists.txt`).

No image that DiscJuggler, `chdman` or a dumping program wrote has been read by a test: there is none that may be kept here. Version 2 of CDI is the least sure: the readers of the format do not agree about 9 bytes, and both ways are tried.

## Origin

Nothing was brought. Read, and written again:

| Origin | Licence | For |
|---|---|---|
| [Senryoku/Deecy](https://github.com/Senryoku/Deecy) `13f9a94`, `src/dreamcast/disc` | MIT | the CDI description, sessions |
| [DCRecomp/BlueStingerRecomp](https://github.com/DCRecomp/BlueStingerRecomp) `13b7b8f`, [HeadHunterRecomp](https://github.com/DCRecomp/HeadHunterRecomp) `f479444` | MIT | CDI version 2 and what it leaves open; CDs with a boot file that is not scrambled |
| [mamedev/mame](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/lib/util/cdrom.cpp` | BSD-3-Clause by its header | what the comments in a CUE mean, GDI, tracks of a GD-ROM's CHD |
| [KallistiOS](https://github.com/KallistiOS/KallistiOS) `2c95990`, `utils/makeip`, `utils/scramble` | BSD-2-Clause; the second has no licence in its files | the fields and the checksum of the description; the numbers of the scrambling, which are the boot ROM's |
| [flyinghead/flycast](https://github.com/flyinghead/flycast) `b515623` | GPL-2.0 | behaviour only: which images people have, sessions that a CD's image does not say |
