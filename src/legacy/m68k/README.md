# legacy_m68k: a 68000 that interprets

`m68k::M68000` (`include/nue_legacy/m68k/m68k.hpp`): the sound processor of the Saturn. Its program is a file of the game, uploaded to sound memory while the game runs, and everybody who plays Saturn games
interprets it: at 11.3 MHz there is nothing to gain by translating it.

Module `nue_legacy_m68k`, option `NUE_WITH_LEGACY_M68K`, tests `nue_test_legacy_m68k_*`. It names no console.

State: the header; the processor is not written yet.
