# Third-party code in the GameCube modules (`src/legacy/gamecube`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md); what the GameCube shares with the Wii is in [THIRD_PARTY_DOL.md](THIRD_PARTY_DOL.md).

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| Disc drive commands | decided, as the starting point | `system/` | [pureikyubu](https://github.com/emu-russia/pureikyubu) `69572aa`: `src/{di,dvd}.cpp` | CC0-1.0 | **yes** |
| Broadband Adapter registers, a small network behind it, the Game Boy Advance cable | decided, as the starting point | `net/` | the same: `src/{bba,bbaudp,gbalink}.cpp` | CC0-1.0 | **yes** |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| Dolphin `fdecfb0` (`HW/EXI/`, `HW/DVD/`, `HW/SI/`, `HW/StreamADPCM.cpp`) | GPL-2.0-or-later | behaviour |
| YAGCD | document | registers and formats |

## For the owner

- See the notes on CC0 and on firmware in [THIRD_PARTY_DOL.md](THIRD_PARTY_DOL.md).
