# Dreamcast: loader

Discs (`dreamcast::GdDisc`: GDI, CUE, CDI, CHD through the module `chd`), the description at their start, the boot file, and the tool that makes a program file of it for `nue_sh_recomp`.

Module `nue_legacy_dreamcast_loader`, option `NUE_WITH_LEGACY_DREAMCAST_LOADER`, tests `nue_test_legacy_dreamcast_loader_*`. What the console's modules agree on is in `include/nue_legacy/dreamcast/dreamcast.hpp`; the family is described in
[src/legacy/sh/README.md](../../sh/README.md).

State: the folder and the headers that other modules use; nothing is written yet.
