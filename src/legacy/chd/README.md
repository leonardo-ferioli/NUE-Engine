# legacy_chd: compressed disc images

`chd::Image` and `chd::open_disc` (`include/nue_legacy/chd/chd.hpp`): the disc images that MAME's `chdman` writes (`.chd`), as a disc of the module `disc` or as the tracks of a GD-ROM. A module of its own because it
brings a library with three decompressors, which nobody needs who keeps discs in another form. It names no console: PlayStation, PlayStation 2, PSP, Dreamcast and Saturn can all use it.

Module `nue_legacy_chd`, option `NUE_WITH_LEGACY_CHD`, tests `nue_test_legacy_chd_*`. Depends on `disc`, of which it needs the header only, and on the repository's zlib (`nue_legacy_use_inflate()`).

```cpp
std::string error;
std::unique_ptr<disc::Disc> disc = chd::open_disc("game.chd", &error);         // sectors from 0:02:00 on, as every other format gives them
std::unique_ptr<chd::Image> image = chd::Image::open("gd-rom.chd", &error);    // tracks and frames, for whoever places them
```

One thread at a time reads an image. Memory: the table of the hunks (12 bytes for each), and `OpenOptions::cached_hunks` hunks that stay uncompressed (8 when nothing is said, 19,584 bytes each on a CD).

## Files

| File | What |
|---|---|
| `hunks` | the file: its hunks, a cache of them, its records; what is wrong with it, in words. The only one that calls libchdr |
| `tracks` | what the records say: tracks, sessions, a DVD |
| `image` | `Image`: a frame, its samples in the order of the disc, its subcode |
| `sector` | where the data are in a sector; whole sectors made of what the image keeps |
| `layout` | the tracks one after the other, with their pauses |
| `subchannel` | Q: made from a position, or from a file beside the image |
| `disc` | `open_disc` |
| `libchdr_config.h` | how libchdr is built, and its names with a prefix |
| `third_party/` | libchdr and its decompressors, a library of its own (`nue_legacy_libchdr`) |

## What it covers

| | |
|---|---|
| **Implemented** | |
| versions | 5, compressed and not; 4 and 3, of discs. Checksums of hunks and tables are always compared |
| codecs | `cdzl`, `cdlz`, `cdzs`, `cdfl` (CD: Deflate, LZMA, Zstandard, FLAC), `zlib`, `lzma`, `zstd`, `flac`, `huff` (DVD), hunks without compression and hunks that repeat an earlier one |
| records | `CHT2` and `CHTR` (CD), `CHGD` and `CHGT` (GD-ROM; the second keeps audio as the disc does), `CHCD` (the oldest table, in both byte orders), `CHSE` (sessions, with and without the track), `DVD ` |
| tracks | the eight types of `chdman` and their other names: mode 1, mode 2 of forms 1, 2 and mixed, 2048, 2324, 2336 or 2352 bytes a sector, audio |
| pauses | in the image or left out (`TrackInfo::pregap_in_image`), and what follows a track (`postgap`): `open_disc` gives silence, or sectors without data of the track's kind |
| whole sectors | when the image has less than 2352 bytes: synchronization, address, subheader, the check and the error correction, for mode 1 and mode 2 form 1 (`complete_sector`) |
| subchannel Q | from the tracks: position, pause counting down to 0, what follows the last track. From `<image>.sbi` (its sectors get a wrong checksum, which is their purpose) or `<image>.sub` beside the image, as `disc.hpp` promises; from the image, where it keeps the 96 bytes as they were and their Q has a right checksum |
| **Accepted and ignored** | |
| the hashes of the whole image | not compared; the checksums of the hunks are |
| the types of pauses | `PGTYPE` only says whether the image has the pause; it is read with the type of its track. `PGSUB` is not looked at |
| records with other names | left out |
| **Refused, with a message** | |
| an image with a parent | it keeps only what is different from another image. `chdman copy` makes a complete one |
| unknown codecs, versions 1 and 2, hard disks, laser discs | the first are named by their letters; the others are no discs |
| records that contradict the image | tracks that are missing, there twice, longer than the image, or not understood |
| damaged tables and headers, a file that is cut short | |
| `open_disc` of a GD-ROM | its second area lies at fixed addresses, which `dreamcast/loader` knows. `Image` opens it |

A damaged hunk does not stop an image: `read_frame`, `read_data` and `read_raw` return false for its sectors, the log says which hunk it is, and the others are read.

Missing: images with a parent; sessions placed where the disc has them (the image does not keep how far apart they are; the tracks follow each other, and the log says so); indexes after 1, catalogue numbers and the
control bits for copying and emphasis, which the format has no place for (they are there when the image keeps the subcode).

## Where it differs from the disc

- A first track that has a pause of exactly two seconds which is not in the image begins at sector 0: these are the two seconds that every disc begins with. MAME puts it at 150. Any other length comes on top of them, as there.
- `read_data` of a sector of mode 2 form 2 gives the first 2048 of its 2324 bytes, which is what a drive gives that is told to send 2048.
- A DVD has no modes and no subchannel. Its track says mode 2, `read_raw` makes a sector of mode 2 form 1 as the module `disc` says for an `.iso`, and `read_q` gives zeros.

## Decisions

- **The repository's zlib, not libchdr's miniz.** libchdr has a way to use zlib (`CHDR_SYSTEM_ZLIB`). The module `disc`, which this one needs, has it already for `.cso`, so a program carries one inflate and not two. And miniz's
  names are not free: bimg, which the renderer links, defines the same ones (`mz_*`, `tinfl_*`) in every program with `nue_gfx`.
- **Names.** libchdr's functions that do not begin with `chd_` are common words of C (`bitstream_read`, `huffman_decode_one`, `ecc_generate`). `libchdr_config.h`, which is read before each of its files, gives them a prefix. dr_flac is in
  `nue::audio` too, in another version; here its functions are static in the one file that includes them. LZMA's have libchdr's own prefix. Zstandard is nowhere else in the repository, SDL or the renderer, and keeps its names.
- **No assembly.** The LZMA SDK's fast decoders for x86-64 and ARM64 are not taken: another tool in the build, for hunks that take less than a millisecond.
- **References are counted before they are followed.** A hunk can be the same as an earlier one, and libchdr follows that in a call inside another. A table in which more than 8 follow each other is damaged; `chdman` writes one step.

## Tests

Images are written by the test (`chd_writer.hpp`): the format, a Deflate encoder with fixed codes, one for FLAC, one for MAME's Huffman codec. What needs a real compressor is in `codec_data.inc`, two hunks of generated bytes compressed by zlib,
by 7-Zip (whose LZMA encoder is the one that `chdman` has) and by Zstandard; `codec_data.py` made it and says how.

| Test | Checks | Where the expected results come from |
|---|---|---|
| `contents` | every type of track, records in any order, a GD-ROM, sessions, the oldest table in both byte orders, a DVD, records that make no sense | MAME's writer of these records, read; counted by hand |
| `image` | frames, audio turned round, subcode, sectors kept in part, reading in any order with caches of 1 to 100 hunks, versions 3 and 4 with each kind of entry | the bytes that were put in |
| `codecs` | each codec, for a CD and a DVD, next to hunks that are not compressed and hunks that repeat; subcode behind FLAC; sectors whose synchronization and correction the reader makes | the bytes that were compressed; the correction from its definition |
| `sector` | the check and all 138 lines of the error correction, addresses, subheaders, where the data are | ECMA-130: each line of the code adds up to 0 in its field, computed in the test |
| `disc` | four tracks with every kind of pause, all modes, the first two seconds, Q in and between tracks and after the last, `.sbi`, `.sub`, subcode in the image, a DVD | worked out by hand; the checksum from its polynomial |
| `damage` | each message; a damaged hunk between two good ones; references without end; and an image with each byte of its header, records and table wrong once, some of its hunks', and cut in hundreds of places: no crash, and no wrong sector is ever given | the image before it was damaged |
| `beside_audio` | the module in one program with NUE's audio module: both copies of dr_flac, each with its own functions, give the same samples | the samples that were put in |

No image that `chdman` wrote has been read by a test: there is none that may be kept here.

## Origin

`src/legacy/chd/third_party/libchdr`, with the folders of the original; files unchanged. Left out: miniz, the assembly, the second FLAC decoder, tests and build files. Rows for the register ([THIRD_PARTY_SH.md](../../../docs/THIRD_PARTY_SH.md)):

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| libchdr 0.3.0 | `third_party/libchdr/include/libchdr`, `src` | [rtissera/libchdr](https://github.com/rtissera/libchdr) `72db197125ab29f1ef3bec4066884ec0e10851c8` | BSD-3-Clause, (c) Romain Tisserand (`LICENSE.txt`); files after MAME's, (c) Aaron Giles, with the same terms in their headers | yes |
| LZMA SDK 26.02, decoder | `third_party/libchdr/deps/lzma-26.02` | the same, `deps/`; [7-zip.org/sdk.html](https://7-zip.org/sdk.html), Igor Pavlov | public domain (`LICENSE` beside it) | yes |
| Zstandard 1.6.0, decoder in one file | `third_party/libchdr/deps/zstd-1.6.0` | the same, `deps/`; [facebook/zstd](https://github.com/facebook/zstd) `v1.6.0` | BSD-3-Clause, (c) Meta Platforms, or GPL-2.0 at choice: taken under the first. libchdr has no text beside it; `LICENSE` is the one of the tag `v1.6.0` | yes |
| dr_flac 0.13.4 | `third_party/libchdr/include/dr_libs` | the same; [mackron/dr_libs](https://github.com/mackron/dr_libs), David Reid | public domain or MIT-0 (at the end of the file; `LICENSE` beside it) | yes |
| zlib 1.3.1, inflate | `src/audio/third_party/zlib`, not copied | [THIRD_PARTY_AUDIO.md](../../../docs/THIRD_PARTY_AUDIO.md) | zlib | yes |

Read, and written again: the meaning of the records and the order of tracks and pauses in [mamedev/mame](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/lib/util/cdrom.cpp` and `src/tools/chdman.cpp` (BSD-3-Clause by
their headers); the SBI format in [psx-spx](https://github.com/psx-spx/psx-spx.github.io), `cdromfileformats.md`.
