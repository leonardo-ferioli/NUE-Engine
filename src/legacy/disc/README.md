# Discs

The disc of a console, from the files that people keep it in: sectors by number with their subchannel Q (`disc/disc.hpp`), and the ISO 9660 file system on top (`disc/iso9660.hpp`). It also writes small images, for
tests. It names no console: PlayStation, PlayStation 2, PSP and Dreamcast use it.

Module `nue_legacy_disc`, option `NUE_WITH_LEGACY_DISC`. It depends on `nue::nue` (files through `nue/storage.h`, so that a path is one of the system or `root:name`) and, inside, on zlib's inflate. Tests
`nue_test_legacy_disc_*`.

```cpp
std::string error;
auto disc = nue::legacy::disc::open(path, &error);                 // null: `error` says what the file is and what it would take
nue::legacy::disc::FileSystem files;
if (disc && files.mount(*disc, &error)) files.read_all("SYSTEM.CNF", &text);
```

One thread at a time uses a disc and the file systems on it.

## What it reads

| Form | State |
|---|---|
| `.iso`, `.bin`, `.img` alone | sectors of 2048, 2336, 2352 and 2448 bytes (2352 and the subcode), found out by the pattern of a sector or by the volume descriptor. The two seconds before sector 0 are left out when a file has them |
| `.cue` | `FILE` (BINARY, MOTOROLA, WAVE of 44100/16/2), `TRACK` (AUDIO, CDG, MODE1 and MODE2 of every length, CDI), `INDEX 00` to `99`, `PREGAP`, `POSTGAP`, `FLAGS`. Several files, several lengths in one file. A name is also found when its letters are upper or lower case otherwise, when it has the path of another machine, and when sheet and image were renamed together |
| `.ccd` with `.img` | the tracks, with their pauses when the sheet has them |
| `.sub`, `.sbi` beside any of these | subchannel Q: `.sub` in either order of its bits; `.sbi` with its three formats. In these sectors the checksum is wrong, on purpose |
| `.cso` | versions 0 and 1, blocks of 2 KiB to 16 MiB, stored and compressed, shifted offsets; whatever flat image is inside |
| a folder | the files get sectors in the order of their paths and are read when their sectors are; `read_data` gives descriptors, path tables and folders too |
| `from_memory` | 2048 or 2352 bytes a sector |

Everything has 64-bit offsets. `OpenOptions` has what reading takes of this machine: how much is read ahead, how many blocks stay uncompressed, how many files stay open.

ISO 9660: the primary volume descriptor, folders of any length, both forms of each number (the second when the first points off the disc), extended attribute records, interleaved files, files in several pieces that follow
each other, versions, associated files, the attributes and file numbers of CD-ROM XA. `at_sector` finds the file of a sector, for games that only have numbers; its index is made when it is asked for the first time.

## What it takes and does nothing with

In a cue sheet: `CATALOG`, `ISRC`, `TITLE`, `PERFORMER`, `SONGWRITER`, `CDTEXTFILE`, `REM`. A command that is not known is left out with a line in the log. `REM SESSION`: the tracks of several sessions follow each other,
without what lies between them on the disc; the log says so.

## What it does not read

`open` says what the file is, and what can be done with it, for each of these:

- `.chd`: a module of its own reads it (`chd`, of the SuperH consoles), and implements the same `Disc`. `chdman` makes other forms of it.
- `.zso`, `.jso`, `.dax`, `.ecm`, `.mds`, archives. `.cso` of version 2, which may have LZ4 inside.
- Encrypted images, and the packages of the PSP (`.pbp`). There are no keys here.
- A cue sheet with MP3, AIFF or FLAC files; the sheet of a GD-ROM; `.ccd` with several sessions.

Not read, with a line in the log: `.sbi` and `.sub` that are damaged; pieces of a file of more than 4 GiB, or that do not follow each other. Not looked at: Joliet, Rock Ridge and UDF, which describe the same files as ISO
9660 on the discs of these consoles; `.lsd` and other lists of wrong sectors.

## Where it differs from a drive

- Nothing takes time. The seek and the speed of a drive are the business of the console's drive.
- The error codes of a sector (EDC and ECC) are not made: when an image has only the data, `read_raw` has zeros there. What an image has is given as it is, and not checked.
- `read_q` reports the position in every sector. A disc has the catalogue number or the code of a recording in one of a hundred; those come only from a `.sub`.
- The name of a file may be any that fits in its record. The standard allows capital letters, digits and `_`, and a console's own function may be stricter than `find`.

## Files

| | |
|---|---|
| `image/open.cpp` | which form a path is |
| `image/source.*` | bytes from a file, from memory, from a part of another source |
| `image/sheet.hpp`, `layout.cpp`, `image.cpp` | every form becomes a sheet: files, tracks, indexes. The layout says where each stretch of sectors is on the disc, and one class reads from it |
| `image/sector.*`, `subchannel.*` | the 2352 bytes of a sector; the 12 of Q |
| `image/cue.cpp`, `ccd.cpp`, `flat.cpp`, `cso.cpp`, `folder.cpp`, `other_forms.cpp` | one for each form |
| `iso9660/file_system.cpp` | reading |
| `iso9660/volume.*`, `builder.cpp` | writing: descriptors, path tables, folders. Used by `ImageBuilder` and by a folder that is a disc |

A new form is a function that fills a `Sheet`, or a `Source` with flat sectors, and a line in `open.cpp`.

## Tests, and where their truth comes from

The tests write every disc themselves, by the definition of the form and without the code of the module; files go to a temporary folder. `ImageBuilder` is the exception, since the others begin with it: `test_builder` takes
its images apart by the standard, and compares the path tables, which the reader does not use, with the folders.

| Test | |
|---|---|
| `position` | BCD and positions |
| `builder`, `iso9660` | names in every way of writing them, reading at odd places over the end of a sector, folders of several sectors, sectors to files, damaged images |
| `images`, `cue`, `ccd`, `cso`, `folder` | a loader finds each file by its path and by its sector in every form, and what is refused is refused with a reason. `cso`: also a Deflate stream that was written by hand |
| `subchannel` | Q against a sector worked out by hand and a checksum by long division; `.sub`, `.sbi`, subcode in the image |
| `large` | images of more than 4 GiB, which a provider of `nue/storage.h` makes up |

No image of a real disc was read by these tests.

## Origin

Everything here was written for NUE, from the published standards: ECMA-119 (ISO 9660), ECMA-130 (sectors and subchannels of a CD-ROM), RFC 1951 for the tests' compressed blocks. The layouts of `.cue`, `.ccd`, `.sub`,
`.sbi` and `.cso`, and how the drive of the PlayStation takes a Q with a wrong checksum, were read in the psx-spx notes (`psx-spx/psx-spx.github.io`, commit `6d7d1bc106a7e0b616b0330fe58401ab1ba57f0f`). They have no
licence: facts were taken from them, no text and no tables. No code was brought from outside. zlib is NUE's copy ([docs/THIRD_PARTY_AUDIO.md](../../../docs/THIRD_PARTY_AUDIO.md)).
