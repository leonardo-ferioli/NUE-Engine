# PlayStation 2: system

The EE's kernel, its DMA controller, interrupts and timers, the link to the I/O processor with its services, the film decoder.

Module `nue_legacy_ps2_system`, option `NUE_WITH_LEGACY_PS2_SYSTEM`, tests `nue_test_legacy_ps2_system_*`. What the console's modules agree on is in `include/nue_legacy/ps2/ps2.hpp`; the family is described in
[src/legacy/mips/README.md](../../mips/README.md).

State: the folder and the headers that other modules use; nothing is written yet.
