# Third-party code in the Saturn's modules

`src/legacy/saturn`. What the family shares, the 68000 among it, is in [THIRD_PARTY_SH.md](THIRD_PARTY_SH.md).

## In the tree

Nothing yet.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree.

| Component | For | Origin | Licence |
|---|---|---|---|
| tables of the sound chip, its effect processor | `audio/`, adapted | [mamedev/mame](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/devices/sound/scsp.cpp`, `scspdsp.cpp` | BSD-3-Clause by the files' own headers (ElSemi, R. Belmont) |
| the signal processor of the system control unit | `system/scu_dsp`, adapted | the same, `src/devices/cpu/scudsp/*` | BSD-3-Clause by the files' own headers (Angelo Salese, Mariusz Wojcieszek) |
| registers and programs of the controllers | `input/`, facts | the same, `src/devices/bus/sat_ctrl/*` | BSD-3-Clause by the files' own headers (Fabio Priuli, Angelo Salese) |
| disc image builder, small programs with expected pictures and sounds | tests, written again in C++ | [sconus/saturn-recomp](https://github.com/sconus/saturn-recomp) `1ed1a6e1bfb540e9d70426e370dc1d67da8714bd`, `tools/mkdisc`, `tests/` | MIT, Serge Conus |
| the modem in the cartridge slot | `net/`, adapted | [callumjenkins/saturn-recomp](https://github.com/callumjenkins/saturn-recomp) `a7dfd0329533ad20d6918a51d0ea52b1cca812e5`, `runtime/src/machine/modem.cpp` | MIT |

sconus/saturn-recomp is also the best description of the whole machine; what is written here from it says so in the file.

## Read, not copied

MAME's `saturn.cpp`, `saturn.h`, `stv.cpp` (LGPL-2.1-or-later: the drawing of VDP1 and VDP2), [Ymir](https://github.com/StrikerX3/Ymir) `e12c868` (GPL-3.0; its developer notes list which games depend on what),
[satrecomp](https://github.com/tmcleroy/satrecomp) `c252cbc` (GPL-3.0), Mednafen (GPL-2.0), Yabause and Kronos (GPL-2.0), [SaturnRecomp](https://github.com/sonsegajp/SaturnRecomp) `26c9715` (no licence).

## For the owner to look at

1. **sconus/saturn-recomp says MIT and that it "read the numbers" of Mednafen and Yabause without copying code.** Timing constants and rules of behaviour do come from GPL sources. Whether its files may come in as
   they are, or only serve as a description, is for the owner; here nothing of its run time is copied, only test programs.
2. **hiroshiyui/5thPlanet** (`a769fa7`, MIT) calls parts of itself ports of Mednafen, some "verbatim". Not used.
3. **GunyaDrive and ProjectGauntlet** (DanimanX, MIT) have both picture processors as compute shaders, and do not say where the exact stepping of the lines comes from. Read for the idea.
4. **Sega's code inside homebrew kits** (security code of the disc, SGL, sound drivers) is never needed and never copied.
