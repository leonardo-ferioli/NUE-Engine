# legacy_xbox_bridge: between recompiled code and NUE

Memory, the kernel's import table, guest threads, interrupts, time and the bus the console's chips are on. Option `NUE_WITH_LEGACY_XBOX_BRIDGE`, target
`nue::legacy_xbox_bridge`.

| Header | |
|---|---|
| `bridge/bridge.hpp` | `Bridge`: puts the parts together, loads a title, runs it; it is the `Machine` of the recompiled code and the `DeviceHost` of the chips |
| `bridge/memory.hpp` | the 4 GiB: pages of the user region that take pages of RAM, RAM in one piece at `0x80000000` and again at `0xF0000000`, the kernel's own data |
| `bridge/exports.hpp` | an address for each of the kernel's 371 exports; `NUE_XBOX_EXPORT` gives it a host function and checks its signature when it compiles |
| `bridge/processor.hpp` | one processor: guest threads as fibers of one host thread, priorities, IRQL, interrupts, DPCs, what happens at a time |
| `device.hpp`, `clock.hpp`, `memory_map.hpp`, `kernel_types.hpp` | shared with the other modules of the console |

`recomp.toml` is what the recompiler has to know of this console.

## Differences from the console

- Interrupts come in at backward branches, when they are enabled, when the IRQL falls and when a thread waits; not between any two instructions.
- Interrupt routines have a stack of their own, and each thread its own thread block at `fs:[0]`; the console has one that it rewrites.
- Protections of pages are kept and answered, not enforced.
- A page of the user region is not visible at `0x80000000` plus its physical address; chips find it, code does not.

## Tests

`memory`, `processor`: without recompiled code, on a clock that gives the same run every time.
