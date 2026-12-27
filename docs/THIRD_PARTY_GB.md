# Third-party code in the Game Boy's modules

`src/legacy/gb`. The processor and its recompiler: [THIRD_PARTY_SM83.md](THIRD_PARTY_SM83.md). What the Color adds: [THIRD_PARTY_GBC.md](THIRD_PARTY_GBC.md).

## In the tree

Nothing yet.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree.

| Component | For | Origin | Licence |
|---|---|---|---|
| devices that catch up when they are touched: picture, sound, timer, serial port, mappers | all modules, adapted | [binji/binjgb](https://github.com/binji/binjgb) `666cb0c8cd52b9a34fcea8f4b3ff00f26dcba447`, `src/emulator.c` | MIT, (c) 2016 Ben Smith |
| band-limited steps, exact behaviour of the sound, the printer, clocks of cartridges, saves | `audio/`, `net/`, `system/`, `loader/`, adapted | [LIJI32/SameBoy](https://github.com/LIJI32/SameBoy) `ea667ad79aa28409f034b1fd6da7304e1844750d`, `Core/` | Expat, (c) Lior Halphon |

What those projects carry of the maker's stays out: the logo of the header, the palettes of the boot ROM, the borders and sounds of the Super Game Boy.

## Read, not copied

[Pan Docs](https://github.com/gbdev/pandocs) `728441a` (CC0) is the documentation all of it is written from. mGBA `40d1a94` (MPL-2.0), gambatte `5a41a68` (GPL-2.0), mooneye-gb `3856dcb` (GPL-3.0), gbe-plus `4db249f` (GPL-2.0).

Fetched by CI at a fixed commit, never stored here: mooneye-test-suite `31510e1` (MIT), dmg-acid2 `8a98ce7` (MIT). Built test ROMs contain the logo.

## For the owner to look at

1. **The Mobile Adapter** (a telephone modem, Japan): `REONTeam/libmobile` `0704f56` is LGPL-3.0-or-later. An own version can be written from public documentation; no game needs it to run. Pending.
2. **blargg's test ROMs** state no licence: by hand only.
3. **Super Game Boy**: colours and borders that some 300 cartridges carry. Not part of the console and not written; the commands that start code on the Super Nintendo's processor cannot be answered without one.
