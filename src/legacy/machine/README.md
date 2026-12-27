# legacy_machine: guest time, devices and the bus

What Dreamcast, Saturn, Game Boy and Game Boy Color have in common whatever their processor is. These consoles have no system to call: a game writes to devices, and devices answer later. The four use the same
small vocabulary for that, so the sound chip of one is written and tested like the picture unit of another, with no processor and no bridge.

| Header | What |
|---|---|
| `machine/clock.hpp` | `Clock`, `Event`: guest time, and what happens at a time. The counter itself is a field of the running processor's context (`follow`) |
| `machine/device.hpp` | `Device`: registers at addresses, and transfers in blocks; `DeviceMap` |
| `machine/bus.hpp` | `Bus`: what a device may ask of its machine: interrupts, time, memory, whole transfers to a device that it does not know |
| `machine/serial.hpp` | `SerialEnd`, `SerialPort`: a serial line between the port on a processor's chip and what is plugged into it |
| `machine/endian.hpp` | `be<T>`, `le<T>`, `load_be`, `store_le`, ... |
| `machine/fatal.hpp` | the stop with a message, and the handler that tests install |
| `machine/float_scope.hpp` | `HostFloatScope`: the host's rounding while a device that the guest called computes |

Implemented: all of it (`serial.hpp` is an interface and nothing else). Tests: `nue_test_legacy_machine_clock`, `nue_test_legacy_machine_device`. For the tests of devices: `tests/legacy/machine/support/test_bus.hpp`,
and over it `tests/legacy/saturn/support/test_bus.hpp` (with the time of the picture) and `tests/legacy/gb/support/test_bus.hpp` (with the system counter).

**Relation to the MIPS consoles.** `src/legacy/mips` has the same `Clock`, `Device` and `Bus` inside its family module, with the 128-bit registers of the PlayStation 2 and one counter shared by all threads of
a processor. This module came from there (NUE's own code) with two changes: time is a field of the context, so that two processors can take turns, and nothing of it is about MIPS. One module could serve both:
[docs/REQUESTS_sh8.md](../../../docs/REQUESTS_sh8.md), J2.
