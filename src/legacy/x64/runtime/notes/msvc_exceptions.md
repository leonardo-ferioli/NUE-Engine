# Microsoft's exceptions over recompiled code

For titles compiled with Microsoft's compiler (Xbox One). A PlayStation 4 title brings its own unwinder as recompiled code and needs none of this. Contract: the end of
`nue_legacy/x64/runtime.hpp`; inside: `runtime/unwind_msvc.hpp`.

| File | Subject |
|---|---|
| `unwind_msvc.cpp` | images in memory, unwind codes, the list of the host's calls, the search, leaving functions, running blocks |
| `frame_handler3.cpp` | what is thrown, which catch takes it, its object, destructors; the tables of `__CxxFrameHandler`, `2`, `3` |
| `frame_handler4.cpp` | the compressed tables of `__CxxFrameHandler4` |
| `seh.cpp` | `RaiseException`, `__try` blocks |
| `windows_names.cpp` | names of types for messages |

## For the host program

```cpp
x64_register(title_module);                                          // after the image is loaded: the unwind data is read from its headers in memory
xone::set_guest_call(&x64_call_guest, &x64_start_guest);             // every call into the title goes through these two
xone::set_raise_hook(&x64_raise);                                    // RaiseException; without it nothing asks the title's filters
xone::set_exception_hooks({&x64_cxx_throw, current, &x64_host_types});        // tests/legacy/xone/title/recompiled.cpp shows `current`
```

Code in the image must stay readable at its place: an epilogue of version 1 is known by its instructions only.

## The way of an exception

A recompiled function is a C++ function of the host, and the title's stack is separate from the host's. The return addresses on the title's stack are the original ones, so its unwind data can be
used as it is.

1. **Search.** From the throw outwards, one function at a time, as `RtlVirtualUnwind` does it. Nothing is changed yet, so when nobody takes the exception `x64_unhandled` is called with the
   stack as it was. A function's tables say who takes it; filters of `__except` run now.
2. **The catch gets its object**, copied while everything still stands, as the console does it.
3. **Leaving.** Destructors and `__finally` blocks of the functions in between run from the inside out, below the part of the title's stack that is in use.
4. **The catch block** runs as a function of its own, with the frame of its function in `rdx`. When it ends, what was thrown is destroyed, unless an outer catch block still has it.
5. **Going on.** `X64Resume` ends the host's calls down to the function that caught it, which goes on in its middle.

When the host is between the throw and the catch (the title called `std::sort` of the layer, which called back), step 3 to 5 are done in parts. The host's calls into the title are a list in the
context (`X64Context::calls`), and each part of the title's stack ends at one of them. The exception leaves the inner part, passes through the host function as a C++ exception, so that the
destructors of that one run in their turn, and the function that takes it finishes the work in `x64_land`, which the recompiler writes into every function of a Windows image that has resume
points. What was thrown can be a local variable of that host function: it is moved, byte by byte, to memory that lives as long as the exception.

When a block that runs in steps 1, 3 and 4 throws itself, the search goes on from there: out of a filter to where the first exception was thrown; out of a catch block or a `__finally` to the
function that has it, as far as that one was left already. The old exception is destroyed when it was thrown in C++ and its catch block is the one that is left.

## What there is

| | State |
|---|---|
| Unwind codes of versions 1 and 2, chained entries, entries that refer to another, frame registers, machine frames | done |
| Unwind codes of version 3 | missing. Only libraries of recent Windows have them; the exception stops with "the unwind data of a function is damaged" |
| Epilogues | done. The handler of a function in its prologue or epilogue is not asked, as on Windows |
| Tables `19930520` to `19930522` | done. The lists of types that `throw(...)` allows are not looked at |
| Tables of version 4, functions in several pieces, both forms of places where a function goes on | done |
| Catch by value, by reference, by pointer to a base, of virtual bases, `catch (...)`, `const`, handles of the Windows Runtime | done |
| `throw;`, exceptions out of a catch block, `try` inside a catch block, `x64_current_exception` | done |
| `noexcept`, a destructor or a copy constructor that throws | `x64_unhandled` says so. The console calls `std::terminate`, and with it the title's own `set_terminate` function: that is not called here |
| Functions compiled for C++ exceptions only (`/EHs`) | an exception of `RaiseException` passes them without running destructors, as on the console |
| `__except`, filters, `__finally`, a filter that says "go on" | done |
| What a filter writes into the CONTEXT it gets | ignored: "go on" returns from `RaiseException` with the registers as they were |
| CONTEXT and EXCEPTION_RECORD for filters | the registers are those after the return from `RaiseException`; segments and flags have the usual values; no debug registers, no upper halves of ymm |
| A C++ exception that `__except` takes | what was thrown is not destroyed, as on the console |
| **Faults of the processor** (access violation, division by zero) | **not turned into exceptions**: the host's own handler gets them. A title that catches them in `__except` stops there |
| `_local_unwind` (a `goto` or `return` out of a `__finally` or a `__try`), `longjmp` that runs destructors | missing. `x64_nonlocal` goes to a place without running anything |
| Vectored handlers, `SetUnhandledExceptionFilter`, `RtlUnwind` called by the title | not here: they are functions of the system, and the layer has them or names them as missing |
| Handlers of other kinds | passed over without a word: most only look at the stack cookie, and their data does not say what they are |

## Differences that could show

- The console runs filters, destructors and catch blocks on top of the stack that threw. So does this, but the frames of the system's own dispatcher are not there: a title that measures the depth
  of its stack sees other numbers.
- A handler is known by its data, not by its name. A script with the same rules over the libraries of a Windows 11 took 990,000 functions for one of the three kinds and 312,000 for another; in seven
  functions the answer was not that of the others with the same handler, and those were passed over.
- A `__finally` or destructor may call the host, which calls the title, which throws and catches: that works. A host function that catches `X64Resume` (`catch (...)` without `throw;`) breaks it.
- The host must not start a guest call on another part of the title's stack in the middle of one: the parts are expected one below the other. Fibers have a context, a stack and a list each.

## What the tests check

`tests/legacy/x64/test_unwind_msvc.cpp` makes titles in memory by hand, and guest functions in the shape the recompiler writes. For the tables of version 3 and version 4: who catches, the
order of destructors, of the host's own and of the end of what was thrown; every register that a function keeps, over frames with pushes, saved registers, a frame pointer and `alloca`; matching of
types; `throw;` and new exceptions out of catch blocks; a host function in between, with an object on its stack and a type of the layer's; functions in pieces; the messages when nobody catches.
Filters that take, refuse, go on and throw; `__finally` that throws; both worlds mixed. On Windows the unwinder is compared with `RtlVirtualUnwind` at the return address of every call in a third
of the functions of ntdll, kernelbase, ucrtbase and combase.

Not checked yet: code that Microsoft's compiler made, run after recompilation. `tests/legacy/xone/title` has two such programs, `cxx.cpp` and `thrown.cpp`.
Written and never run: handles of the Windows Runtime (their references, the function that wants to be called before the throw), machine frames, and what the recompiler itself
writes for a Windows function with resume points (`recomp/emit_function.cpp`): the functions of the test have those lines by hand.
