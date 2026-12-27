# Third-party code in the Game Boy Color's modules

`src/legacy/gbc`. Each module stands on the one of the original with the same name: [THIRD_PARTY_GB.md](THIRD_PARTY_GB.md), [THIRD_PARTY_SM83.md](THIRD_PARTY_SM83.md).

## In the tree

Nothing yet.

## To be brought

| Component | For | Origin | Licence |
|---|---|---|---|
| palettes, attributes, the transfer to video memory, double speed | `gfx/`, `system/`, adapted | [binji/binjgb](https://github.com/binji/binjgb) `666cb0c8cd52b9a34fcea8f4b3ff00f26dcba447`, `src/emulator.c` | MIT, (c) 2016 Ben Smith |
| infrared port | `net/`, adapted | [LIJI32/SameBoy](https://github.com/LIJI32/SameBoy) `ea667ad79aa28409f034b1fd6da7304e1844750d`, `Core/timing.c`, `Core/memory.c` | Expat, (c) Lior Halphon |

Fetched by CI at a fixed commit, never stored here: cgb-acid2 `04c6ca4` (MIT).

## For the owner to look at

**The colours that the boot ROM gives to cartridges of the original** are a table of Nintendo's. It is not here: such a cartridge runs on the original's modules, and a port chooses its shades.
