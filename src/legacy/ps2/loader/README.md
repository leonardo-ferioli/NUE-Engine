# PlayStation 2: loader

The game's ELF, the I/O processor's modules (IRX) and SYSTEM.CNF (`ps2/loader/irx.hpp`), and the tool `nue_ps2_program`.

Module `nue_legacy_ps2_loader`, option `NUE_WITH_LEGACY_PS2_LOADER`, tests `nue_test_legacy_ps2_loader_*`. What the console's modules agree on is in `include/nue_legacy/ps2/ps2.hpp`; the family is described in
[src/legacy/mips/README.md](../../mips/README.md).

State: the folder and the headers that other modules use; nothing is written yet.
