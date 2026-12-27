# PlayStation: system

The kernel (the A, B and C functions, events, threads, exceptions, files), the DMA controller, the timers, the disc drive, the film decoder.

Module `nue_legacy_ps1_system`, option `NUE_WITH_LEGACY_PS1_SYSTEM`, tests `nue_test_legacy_ps1_system_*`. What the console's modules agree on is in `include/nue_legacy/ps1/ps1.hpp`; the family is described in
[src/legacy/mips/README.md](../../mips/README.md).

State: the folder and the headers that other modules use; nothing is written yet.
