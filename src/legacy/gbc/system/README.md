# Game Boy Color: system

KEY1 and STOP, SVBK, the transfer to video memory, the undocumented registers, the state after the boot ROM.

Module `nue_legacy_gbc_system`, option `NUE_WITH_LEGACY_GBC_SYSTEM`, tests `nue_test_legacy_gbc_system_*`. What the console's modules agree on is in `include/nue_legacy/gbc/gbc.hpp`; the family is described in
[src/legacy/sm83/README.md](../../sm83/README.md).

State: the folder and the headers that other modules use; nothing is written yet.
