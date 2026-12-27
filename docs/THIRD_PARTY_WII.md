# Third-party code in the Wii modules (`src/legacy/wii`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md); what the Wii shares with the GameCube is in [THIRD_PARTY_DOL.md](THIRD_PARTY_DOL.md).

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| Requests of IOS: numbers and parameter blocks | decided | `bridge/`, `system/`, `net/` | [libogc](https://github.com/devkitPro/libogc) `635e9e0`: `libogc/{ipc,isfs,es,stm,network_wii}.c`, `libdi/di.c` | zlib-style | **yes** |
| How a gamepad and a pointer become a remote | decided | `input/third_party/aurora` | [Aurora](https://github.com/encounter/aurora) `f77492f`: `lib/revolution/{wpad,kpad.cpp}` | MIT | **yes** |

Not from libogc: `wiiuse/` (GPL-3.0), `libmad/` (GPL), `libtinysmb/`.

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| Dolphin `fdecfb0` (`Core/IOS/`, `HW/WiimoteEmu/`) | GPL-2.0-or-later | behaviour of the devices and of the remote |
| wiiparty-recomp `7830529` | GPL-3.0-or-later | the smallest set of requests a game makes |
| wiibrew.org | wiki | the remote's reports, IPC, low memory |

## For the owner

- **Keys**: discs and WAD files are encrypted with the console's common key. NUE reads extracted discs and holds no key.
- **Nintendo's TLS certificates** are not in the tree; `/dev/net/ssl` uses what the port gives it.
- The decoder of the remote's 4-bit ADPCM is written from the description of the format: Dolphin's is based on FFmpeg's (LGPL).
