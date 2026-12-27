# run/a32: the run time of 32-bit code

What recompiled code of the ARM7TDMI, the ARM946E-S and the ARM11 stands on, and what a console's bridge uses to run it: `nue::legacy_arm_a32`, headers `nue_legacy/arm/a32/{context.h,
module.hpp,run.hpp}`. The four rules that everything relies on are at the head of `context.h`.

| File | What it does |
|---|---|
| `run.cpp` | calls that wait, and where the guest goes on when it does not come back the way it went; depth; the calls of a fiber |
| `call.cpp` | the host calls a function of the guest; the context's own answers from the table; reading code for a comparison |
| `module.cpp` | the table of functions: modules, host functions, what is at an address |
| `compare.cpp` | several modules at one address: the one answers whose bytes are in memory |
| `modes.cpp` | processor modes, banks, exceptions |
| `float_mode.cpp` | the host's rounding and flush to zero while a guest of the ARM11 runs |
| `host.cpp`, `text.hpp`, `text.cpp` | a machine with nothing around the processor, and what it says when it stops |

## What does not nest

A guest function is a C++ function and a guest call a C++ call, so the host's stack follows the guest's as long as functions return to their callers. Games do not always do that. Each call
therefore leaves a frame: the address where it expects the guest, and the stack pointer that it had. After the call the two are compared with where the guest is. When they differ, `a32_resume` decides
which of the waiting calls are over, and nothing else: a host frame holds nothing of the guest, so whichever one goes on, the guest does the same.

| What the guest does | What happens | Needs |
|---|---|---|
| returns for its caller (throws a frame away) | the frames up to the one that waits for exactly this address and stack pointer return | |
| jumps through a pointer instead of calling | the function runs in place of the one that jumped | |
| throws its caller's frame away and jumps to another function (menus, actors) | the frames up to the one that this function will return to (r14, sp) return, and it runs there | |
| `longjmp` up | nobody waits behind the `setjmp`. The call that the same activation has waiting elsewhere is over, and so are all with a lower stack pointer; the function goes on at a landing | that place in the table: `landings = "auto"` finds it |
| recursion | the same address is awaited many times: the stack pointer says which one is meant | |
| a coroutine or a thread that the game switches, without fibers | its code goes on at landings, on top of what waits; coming back to a stack that waits drops what was on top | `landings = "all"`, unless each side switches in its first function |
| the same, with a fiber for each thread | the console's `A32Host::other_stack` is asked first, and changes calls and fibers | `landings = "auto"` when the game saves and loads in two functions, as the SDK of the Nintendo DS does. See below for one function that does both |
| an exception in the middle, whose handler returns to the firmware | an `a32_run` inside `poll`, and `a32_exception_return` after it | |
| the same, and the handler goes back by itself, or to another thread | an `A32Place` waits at the interrupted place like a call | |
| `longjmp` out of a callback that the host made | `a32_run` and `a32_call` say false, and the host function returns at once. With an `A32Place` in `svc` the host's stack stays the same size, without one it grows by that callback | |
| more calls than `A32Core` has room for | the host's stack is dropped and the guest goes on through the table | `landings = "all"`; else it stops and says who waits |

In all of them the host's stack stays the same size however often the guest goes round: the tests go round 100,000 times and measure it.

**One function that saves one stack and loads the other** (`swap(from, to)`), called by both threads from the same place: `a32_back` (`code.h`) compares the address alone before it asks
`a32_resume`, so the frame of the one thread goes on as the other's. The guest does the right thing, but the waiting calls of two threads are now on one host stack, and one of them loses its own later. With
`landings = "all"` that is no loss. With fewer it would take the stack pointer in that comparison as well, which is asked for.

What still grows is a program that goes round through places where nothing says that a call is over: a stack pointer that is moved by hand to a lower address each time, for instance. The depth
limit ends that.

## A console's bridge

```cpp
A32Host host = a32_default_host();                          // and then svc, poll, read, write
A32Core core(host, a32_depth_for(stack_bytes));
core.c.code = &code;
```

- **Interrupts**: the example at `A32Place` in `run.hpp`. A run that begins in an exception's mode is a wall: only an exact address and stack pointer lead out of it to the code below.
- **One context, a fiber for each guest thread** (Nintendo DS): one `A32Calls` for each host stack; `other_stack` finds the thread by `a32_awaits` over the stacks that do not run, or by the range of the stack
  pointer; `a32_change_calls(c, mine, next)` directly before `fiber_switch`. `test_a32_run_fibers.cpp` has the whole of it in fifty lines.
- **A context for each guest thread** (Nintendo 3DS): `fiber_switch` in `svc` or `poll`, nothing else.
- **A C++ exception** may go through guest code and out of `a32_run`; the context is as before the run afterwards, but for the registers.

## Overlays

`A32Code::compare(a32_read_pages, &context)` switches the comparison on, for modules with `extents = true`. The bridge attaches every overlay at the start, watches the pages where they run, and tells
each write there with `a32_wrote_code`. A function is compared (crc32 of its own bytes) when somebody asks for it, and once more after a write to its blocks of 256 bytes. When two overlays both have the
function, the one wins of whose functions the most are in memory: compilers and linkers put the same library function at the same place of two overlays, and each calls its neighbours by name.
No hook into the game's loader is needed, an overlay that was unloaded can still be called, and overlays may overlap in part.

- What is called by name does not ask the table: inside an overlay, calls go to the same overlay. A host function that `set()` puts in the place of a guest one is reached through pointers and
  from other modules only.
- A relocatable module (CRO) is not compared: the loader has changed words of its code. The bridge attaches and detaches it.

## What a look costs

Measured by `test_a32_run_lookup.cpp` on the CI's Linux machines, in nanoseconds.

| | x64 | arm64 |
|---|---|---|
| a function that this context asked for before (1024 of them, `A32Context::cache`) | 1 to 3 | 1 |
| `A32Code::find` among 2,000 functions | 7 | 6 |
| `A32Code::find` among 100,000 | 21 | 23 |
| to attach a module, for each of its functions | 50 | 37 |
| 130 overlays of 400 functions at one address: the first look at a function, with all comparisons | 12,000 | 13,000 |
| the next looks | 1,100 | 1,500 |

A jump through a pointer costs the first of these and three comparisons in `a32_resume`.

## Stops

The default host ends every sentence with the registers and the waiting calls, a recursion once, with the names that `A32Host::name` gives. For a place without a function it says which option puts one
there: `landing_points` or `landings = "all"` behind a call whose frame is gone, `entries` where a function may begin, and which overlays have a function there when their bytes are not in memory.

## Missing

- 32-bit titles of the Switch (`v8a32`): no console here runs them.
- C++ exceptions of Nintendo 3DS titles unwind inside the game's own code and end in a jump to a landing pad: that works as `longjmp` does, when `landing_points` names the pads.
- A change of one `A32Code` while another host thread runs code from it.

## Tests

Each runs in CI on Linux (x64 and arm64) and on Windows. The Android compiler builds the library, not the tests.

| Test | What it checks |
|---|---|
| `test_a32_run.cpp` | functions written by hand: every way back, away for good from each depth (also through functions of the host), a callback that leaves, recursion, 100,000 times `longjmp` out of a callback and 100,000 frames thrown away in one piece of the host's stack, `longjmp` inside an interrupt handler, a way back over 3,000 calls in linear time, C++ exceptions of the host through nested runs; modes and banks |
| `test_a32_run_depth.cpp` | 100,000 calls with room for 200, 1,000 and 3,000; without landings a stop that names who waits, or the interpreter goes on; an interrupt at every call of a guest at its limit |
| `test_a32_run_fibers.cpp` | five threads with a context each that switch in `poll`; four threads over one context that the game's own scheduler switches, in both forms, over fibers and without them |
| `test_a32_run_lookup.cpp` | modules and host functions in any order, relocatable ones at 2,000 places, three overlays over each other, what a look costs |
| `test_a32_run_text.cpp` | the texts of stops, word by word: each kind of missing place in both states and both memories, a recursion of two functions, names |
| `test_a32_run_float.cpp` | the host's floating-point mode around a guest |
| `a32/landing` (`auto`, `all`, `none`) | recompiled for the ARMv4T and the ARMv5TE: `setjmp` and two forms of `longjmp` over three frames, popped frames, two functions that replace each other, 100,000 times each; three threads of the game's own scheduler, 60,000 switches, over fibers with `auto` and without them with `all`; what is said when a landing is missing |
| `a32/interrupt` (`loops`, `blocks`, with and without landings) | recompiled: an interrupt at every poll or some of them, one nested in another, through a firmware that saves six registers and straight into the vector with both ways out of it; every register, flag and bank as before, the work's result as without interrupts; 100,000 interrupts of one loop; the guest ends inside its handler |
| `a32/overlay` | recompiled: a program that copies three overlays over each other and calls them by address, two of them with the same first function |

After [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b`, MIT: `modes.cpp` follows its `runtime/core.cpp`; that a function runs only while its bytes are in memory is its idea (`compare.cpp` is
written anew). [fearkov/zakuro](https://github.com/fearkov/zakuro) `14e5786`, MIT, was read for modules at addresses that are known at run time; nothing of it is here.
