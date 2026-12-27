# host_sockets

The sockets of this machine for the network modules of the consoles: always non-blocking, one set of errors, names, HTTP, and a limit to how far a guest's packets go (`host_sockets/*.hpp`). Each console translates its own
structures and numbers and decides who waits.

Module `nue_legacy_host_sockets`, option `NUE_WITH_LEGACY_HOST_SOCKETS`, tests `nue_test_legacy_host_sockets_*`.

The PowerPC consoles have the same module on their branch (`claude/legacy-consoles-ppc`): the public headers and the contract test here are theirs, byte for byte, so that both sets of consoles meet in one module when
the branches are joined ([docs/REQUESTS_mips.md](../../../docs/REQUESTS_mips.md), J1).

State: the headers; nothing is written yet.
