# system/seh: exceptions

The kernel's part in `__try`, C++ `throw` and the faults of the processor. The handlers (`_except_handler3`, `__CxxFrameHandler`) are in the title and are recompiled with
it; what the recompiler does so that a block can be entered is in [`x86/README.md`](../../../x86/README.md), "Exceptions". `seh.hpp` says which file has what.

## Implemented

| | |
|---|---|
| `RtlRaiseException`, `ExRaiseException`, `RtlRaiseStatus`, `ExRaiseStatus` | the walk of `fs:[0]`, with the console's context record: its floating-point area is an `fxsave` image. The two that begin with `Ex` do not fill that area |
| `RtlUnwind` | returns to its caller whatever address it is given, with the value in `eax`; `ebx`, `esi` and `edi` are lost (`0xDEADDEAD`) |
| what the walk checks | frames outside of the thread's stack or not on 4 bytes; a noncontinuable exception that is continued (`0xC0000025`); an answer that is none (`0xC0000026`); a target that was passed (`0xC0000029`); in an unwind, a frame that is no frame (`0xC0000028`) |
| exceptions inside handlers | every handler runs under a frame of the kernel's: flag `0x10` for the frames that were asked before, and an unwind that comes upon another one goes on where that one was |
| interrupt routines and DPCs | the chain ends where the interrupted thread's frames begin |
| `Kernel::raise`, `Bridge::on_exception` | divide by zero, overflow, `into`, `bound`, `int3`, `int n`, x87 exceptions at `fwait`; statuses that kernel functions raise, which cannot be continued |
| `RtlCaptureContext`, `RtlWalkFrameChain`, `RtlCaptureStackBackTrace`, `RtlGetCallersAddress` | along `ebp` |
| `KeBugCheck`, `KeBugCheckEx`, `RtlRip` | the run ends as a fault with the title's words |
| an exception that nobody takes | the log has the exception and those that led to it, the registers, the frames, and the return addresses on the stack; the run ends as a fault |

Accepted and ignored: `RtlAssert` logs its text and returns; the flags of `RtlWalkFrameChain`, as on the console.

## Where it differs from the console

**"Continue execution".** The handler gives back a context, and the title goes on at its `eip` with its registers. Translated code can be entered only where a function begins, so

- `eip` as it was: a raising call returns; an instruction that faulted is executed once more here, with the registers of the context (a filter that repairs the divisor works). One
  that faults a thousand times in a row stops the title; the console would hang.
- `eip` behind the instruction that faulted: the title goes on there.
- `eip` at an `__except` block, at a place where a catch block goes on, or behind a call of `setjmp`: the function that has the place goes on there.
- any other address lies in the middle of a function: the title stops with that address. A handler that sends the title to a function of its choice is in this group.

**Access violations.** Nothing watches the title's own loads and stores. Memory is one arena of 4 GiB in the host. A read or write through a bad pointer in recompiled code

- finds the page not committed: the host program faults, as any program does. No handler of the title is asked.
- finds something else's page (the kernel's data, a freed allocation that shares a host page): it reads or writes there. Page protections are kept, not enforced.

So a title that probes pointers under `__try` gets no exception from the probe. If it does so on purpose, the port replaces the function that probes (`host_functions` in the
recompiler's configuration) and asks `Memory::mapped`. What the layer sees raises `0xC0000005` as the console does, with the two parameters (1 for a write, the address): a null
or wild pointer given to a function here, and to every kernel function that calls `Kernel::raise(ctx, 0xC0000005)`; that one has no address to give and says 0.

**Smaller things.**

- The address of an exception that a kernel function raises, and of those the walk raises itself, is where the title had called; the console has an address in the kernel.
- The arithmetic flags in a context are those at the last place where the recompiled code wrote them out: right at a fault, old at a call of `RtlRaiseException`.
- `ud2` and other instructions the Pentium III does not have stop the title (`Machine::trap`) instead of raising `0xC000001D`.
- An x87 exception has the address of the `fwait` that met it, not of the instruction that caused it: the unit does not keep that one.
- `int n` with a vector that has no routine raises `0xC0000096`. What the console raises was not found out.
- A chain of frames that goes round in a circle ends the search; the console would follow it for ever.
- A handler needs 2 KiB of the thread's stack. With less the title stops and is told which exception came first.
- The parameters of a breakpoint (3) and of a floating-point exception (1) are those of the kernel of Windows; this console's were not at hand.

## Where the behaviour comes from

The walk and the unwind follow public descriptions of the Windows kernel this one descends from (M. Pietrek, "A Crash Course on the Depths of Win32 Structured Exception
Handling", 1997) and what nboxkrnl does differently for this console (GPL-2.0-or-later, read, not copied): `RtlUnwind` returns, the DPC stack, the bug check. The answers of
`RtlCaptureContext` are those that `xbox_kernel_test_suite` expects of a console. The structures are nxdk's (CC0-1.0).

## Tests

All of them run in CI (`legacy-x86`) on Linux and Windows on x86-64 and on Linux on arm64.

| Test | |
|---|---|
| `nue_test_legacy_xbox_system_seh` | handlers that are host functions: order, flags and arguments of the walk, each check, a context that a handler changes, exceptions and unwinds inside handlers, a DPC, the report |
| `..._seh_faults` | faults at real instructions in guest memory: repaired, passed over, repeated in vain, sent elsewhere; what kernel functions raise |
| `..._seh_trace` | `RtlCaptureContext`, the walk along `ebp`, bug checks |
| `..._seh_windows` | 400 chains made at random, through this walk and through `nue::legacy_win32`'s `Seh`: the same handlers in the same order with the same records |
| `nue_test_legacy_xbox_title_exceptions_*` | a title in an XBE, recompiled, under this kernel: `__except`, nested `__finally`, divide by zero, `catch (...)` of a C++ throw, `longjmp`, filters that repair and pass over, and two runs that end in a report |

The handlers of the console's own C run time were not at hand: the title's are written for the test after their known interface.
