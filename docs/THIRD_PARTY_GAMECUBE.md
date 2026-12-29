# Third-party code in the GameCube modules (`src/legacy/gamecube`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md); what the GameCube shares with the Wii is in [THIRD_PARTY_DOL.md](THIRD_PARTY_DOL.md).

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| Disc drive commands | decided, as the starting point | `system/` | [pureikyubu](https://github.com/emu-russia/pureikyubu) `69572aa`: `src/{di,dvd}.cpp` | CC0-1.0 | **yes** |
| Broadband Adapter: the answer that a driver gives to the adapter's question | yes, altered (one function; the revision and the device are arguments) | `net/third_party/libogc/challenge.hpp` | [libogc](https://github.com/devkitPro/libogc) `635e9e0`: `BBA_Challenge` of `libogc/bba.c` | Zlib (`LICENSE.md` there) | **yes** |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| Dolphin `fdecfb0` (`HW/EXI/`, `HW/DVD/`, `HW/SI/`, `HW/StreamADPCM.cpp`) | GPL-2.0-or-later | behaviour |
| CD-XA, the ADPCM of the disc's sound | public standard (ECMA-130, "Green Book") | the four filters; how the drive keeps its history was read in `StreamADPCM.cpp` and written again |
| YAGCD | document | registers and formats |
| pureikyubu `69572aa` (`src/{bba,bbaudp,gbalink}.cpp`) | CC0-1.0 | the Broadband Adapter and the Game Boy Advance cable: meant as the starting point of `net/`, but its chip differs from the data sheet and its cable has the bytes the other way round, so nothing of it came in |
| libogc `635e9e0` (`libogc/bba.c`), but for the function above | Zlib | in which order a driver uses the registers of the Broadband Adapter |
| Macronix MX98728EC, data sheet PM0723 rev. 1.0 | document, public | the Ethernet chip of the Broadband Adapter; facts only, no text |
| mGBA `40d1a94` (`src/gba/{sio,io}.c`) | MPL-2.0 | what the four commands of the cable do in a Game Boy Advance |

## For the owner

- See the notes on CC0 and on firmware in [THIRD_PARTY_DOL.md](THIRD_PARTY_DOL.md).
