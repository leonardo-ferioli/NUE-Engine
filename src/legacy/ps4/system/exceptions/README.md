# system/exceptions

Signals. A PlayStation 4 title uses them for one thing above all: a garbage collector stops the other threads with `sceKernelRaiseException`, and each of them tells it in a handler where its
stack is and what its registers hold. The rest is what FreeBSD's C library has around that: `sigaction`, masks, `sigwait`.

| file | what it has |
|---|---|
| `types.hpp` | the numbers, and the structures a handler gets: `SignalInfo`, `UserContext`, `MachineContext` |
| `state.hpp` | who has blocked what, what waits for whom, who handles it: one lock for all |
| `deliver.cpp` | from `send`, which any thread may call, to the handler, which runs on the thread it is for |
| `frame` | the memory a handler gets on the title's stack: the registers of the thread, written before it and read back after it |
| `actions`, `raise`, `mask`, `wait` | the functions by subject; declared in `functions.hpp` |
| `exports.cpp` | the tables, and `set_signal_delivery` of `threads/` |

One lock guards everything. It is never held while the title's code runs, and no other lock of the layer is taken with it.

## When a handler runs

**A thread is interrupted at its next call of the system, not at once.** On the console the kernel stops a thread between two instructions. Here a thread runs the host's code between the
title's, and may hold a lock of the host there; a handler that ran at that moment could wait forever for its own thread. So a signal is noted for the thread, and its handler runs:

- at once, if the thread waits: for a mutex, a condition, a semaphore, an event, another thread. The wait goes on afterwards and has lost nothing;
- at the next function of the layer that waits or may wait, if it is running;
- before the call returns, if a thread sends it to itself.

For a garbage collector this means:

- **It is safe.** The thread stands still in a call when the handler runs. What the handler sees are the registers and the stack at that call. Nothing of the title is half done in a register
  that the context does not show.
- **It is later than on the console by as long as the thread calculates without calling anything.** The collector waits for the handlers of all threads, so the slowest one decides.
- **A loop that never calls the system is never interrupted**, and a collector that waits for such a thread waits forever. A loop that waits for another thread by reading a variable is of this
  kind, unless it calls `scePthreadYield` or something else that waits.
- `sceKernelUsleep`, `nanosleep` and the others of `time/` sleep in the host and do not look for signals, neither meanwhile nor when they wake up. A thread that sleeps is reached at the next call
  of another kind, and a loop that only sleeps is like one that calls nothing.

## What a handler sees

`rsp` of the context is the title's stack at the call, without the return address, and `rip` is that address: a collector that reads from `rsp` upwards finds everything, and an unwinder begins
in a function it knows. The frame lies below that, at least 128 bytes away, aligned to 64; or on the stack of `sigaltstack`, if the handler was installed with `SA_ONSTACK`. It has the general
registers, the flags, x87, all of ymm0 to ymm15 and MXCSR, in the layout of FreeBSD 9 and `xsave`.

What the handler changes in it comes back into the thread, `rip` and `rsp` excepted: a handler that sends its thread somewhere else has a line in the log, and the thread goes on where it was.

Handlers of `sceKernelInstallExceptionHandler` get `(signal, context)`; those of `sigaction` get `(signal, info, context)` with `SA_SIGINFO` and `(signal, code, context)` without.

## Functions

| functions | state |
|---|---|
| `sceKernelInstallExceptionHandler`, `RemoveExceptionHandler` | implemented for the console's signals: 1, 4, 8, 10, 11, 30; others are `EINVAL`, a second handler `EAGAIN` |
| `sceKernelRaiseException` | implemented; only signal 30, as on the console |
| `sigaction`, `signal`, `siginterrupt`; `raise`, `kill`, `sigqueue`, `pthread_kill` | implemented |
| `sigprocmask`, `pthread_sigmask`, `sigpending`, `sigsuspend`, `sigaltstack`, `sigblock`, `sigsetmask`; `sigemptyset`, `sigfillset`, `sigaddset`, `sigdelset`, `sigismember` | implemented |
| `sigwait`, `sigwaitinfo`, `sigtimedwait` | implemented |
| `_is_signal_return` | implemented: no frame is the kernel's |
| `sigreturn`, `sigvec`, `getcontext`, `setcontext`, `makecontext`, `swapcontext` | missing: a title that calls one stops with its name |

## Where it is not the console

- Errors of the processor (a wrong address, a division by zero) stop the program with their place. They do not become signals, so handlers for 4, 8, 10 and 11 run only for whoever raises them.
- A new thread blocks nothing; on FreeBSD it blocks what the one that makes it blocks.
- `SA_RESTART` and `siginterrupt` change nothing: every wait goes on after a handler, except `sigsuspend`, `sigwaitinfo` and `sigtimedwait`, which end as POSIX says.
- A signal sent twice before its handler runs arrives once, also with `sigqueue`, with the value of the last one.
- A signal that nobody handles and that ends a process by default stops the program with its number and the thread it was for.
- `longjmp` out of a handler is the business of the title's own C library. The mask stays then as the handler had it.

## Tests

`tests/legacy/ps4/system/test_exceptions.cpp`: who may handle what; the registers a handler sees and changes, among them the upper half of a vector; handlers inside of themselves, once, on their
own stack; masks and what waits behind them. A hundred signals to a thread that waits for a mutex, which still gets it afterwards. A collector: four threads, one of them in a mutex, stop a hundred
times, and each time it finds a reference in a register and one on the stack of every one of them. A handler that ends its thread; signals that are waited for; the ones nobody handles.

They cannot say whether the model is right about the console: the numbers, the structures and the rules of masks come from the source of FreeBSD 9, and which signals the console allows from
published research (`docs/THIRD_PARTY_PS4.md`).
