# host_sound

From a console's sound to NUE's mixer, with the two clocks kept together (`host_sound/output.hpp`): the console leads and gives what it has made (`Push`), or the device leads and asks (`Pull`). The sound modules of
the four MIPS consoles stand on it and know nothing else of the host's audio.

Module `nue_legacy_host_sound`, option `NUE_WITH_LEGACY_HOST_SOUND`, tests `nue_test_legacy_host_sound_*`.

The PowerPC consoles have the same module on their branch (`claude/legacy-consoles-ppc`): the public header and the contract test here are theirs, byte for byte, so that both sets of consoles meet in one module when
the branches are joined ([docs/REQUESTS_mips.md](../../../docs/REQUESTS_mips.md), J1).

State: the header; nothing is written yet.
