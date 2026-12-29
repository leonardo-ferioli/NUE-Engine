# run/a64: the run time of 64-bit code

What recompiled code of the ARMv8-A stands on, and what a console's bridge uses to run it: `nue::legacy_arm_a64`, headers `nue_legacy/arm/a64/{context.h,module.hpp,run.hpp,abi.hpp}`. A guest function
is a C++ function `void f(A64Context& c)`, a guest call a C++ call, and a guest pointer a host pointer.

| File | What it does |
|---|---|
| `run.cpp` | `a64_go`, `a64_enter`, `a64_start`: to a function by its address, a call from the host, a thread; the processor's floating-point mode around them |
| `module.cpp` | `A64Code`: modules, host functions, names |
| `cache.hpp` | what each thread asked for last |
| `table.hpp`, `table.cpp` | where the functions of one module begin: a bit for each instruction and a count for each 32 |
| `places.hpp`, `places.cpp` | which module is at an address, for threads that ask while it changes |
| `host_functions.hpp`, `host_functions.cpp` | host functions by address, likewise |
| `host.cpp` | a console with nothing around the processor, and what it says when it stops |
| `backtrace.cpp`, `peek.hpp`, `peek.cpp` | registers and waiting functions for that text, read in a way that cannot fault |
| `find.hpp` | what the others ask `A64Code` |

`abi.hpp` is a header alone: what a host function takes and gives is known when it is compiled.

## A console's bridge

```cpp
A64Code code;
code.attach(title_module, title_base);                      // and the other modules, each where the loader put it
code.set(address, &a64_host<&my_function>);                 // a host function: any C++ function with the guest's signature
code.name(slot_value, "the import nobody has");             // an address without a function: a call there stops and says this
A64Host host = a64_default_host();                          // and then svc, read_register, ticks
A64Context c;
a64_clear(c, host, code);
c.x[31] = top_of_stack;
const bool returned = a64_start(c, entry);                  // false: the thread ended by A64ThreadEnd
```

From inside a host function, `a64_call<float>(c, callback, 1, 2.5f)` calls the guest. A host function that wants the context takes an `A64Context&` anywhere among its parameters.

## The call standard

Both directions follow AAPCS64 as the SDK's compiler does (LP64, little endian).

| Rule | Here |
|---|---|
| integers, enums, pointers | x0 to x7, then 8 bytes each on the stack. What is narrower than its register is cut on the way in, `bool` to its low byte; what the other bits hold is nobody's business |
| `float`, `double`, 128-bit vectors | v0 to v7, then the stack |
| 1 to 4 equal floating-point members | one register each, all or none; found out for aggregates, also nested ones and arrays. A union, or a class with constructors, has to say it: `a64_floats` |
| other structures to 16 bytes | one or two general registers, all or none; an even first register when aligned to 16 |
| larger ones | the address of a copy, which the caller made |
| a class with its own copy constructor or destructor | an address: the host function takes `const T&` |
| results | the same registers; what is larger than 16 bytes goes where x8 points |
| `...` | `A64VarArgs` as the last parameter: `next<T>()`. A `va_list` is an `A64VaList*` |
| member functions | `a64_host<&Class::f>`; the guest's own pointers to members are `A64Member`, and `a64_call_member`, `a64_call_virtual` call them |

What differs between the two systems does not compile: `long`, `wchar_t`, `long double` and pointers to functions as parameters. The message says what to write instead.

A `noexcept` host function is taken like any other. If it calls the guest, a thread that ends in there and a `longjmp` over it end the program: leave `noexcept` away where a callback may do that.

## What does not nest

| What the guest does | What happens |
|---|---|
| jumps to another function (`b`, `br`, a stub to another module) | the function takes the place of the one that jumped: ten million of them use no more of the host's stack than one |
| `longjmp`, a C++ exception that the guest's own unwinder brings to its landing pad | `a64_go` to the middle of a function throws `A64Resume`. The function that has that place among its own, and whose stack pointer fits, takes it and goes on there, with the registers as the guest left them. Host functions in between are left as by any C++ exception: their destructors run |
| the same, and no such function runs | it stops: "a jump into the middle of a function that does not run any more" |
| the same, and the place is not in the table | it stops, and says which `landing_points` the options want |
| ends its thread deep inside | the host function throws `A64ThreadEnd`, `a64_start` returns false |
| comes back to the host with another stack pointer | it stops: the callback did not keep the call standard |

A context switch that the guest does itself (it saves one stack and loads another) is none of these: see "Missing".

## Floating point

`float.h` and `simd.h` compute with the processor in its usual mode, and with small numbers flushed to zero when the guest's FPCR.FZ says so; the other rounding modes they compute themselves.
`a64_set_fpcr` changes the mode at once. A host function runs in the mode that its thread had before the guest began, and the guest's is there again when it returns, whatever it did (`A64HostMode`).

## What it costs

Measured by `test_a64_run_cost.cpp` and `a64/tail` on the CI's machines, once, in nanoseconds. The machines are shared: a third more or less from run to run.

| | Linux x64 | Linux arm64 | Windows x64 |
|---|---|---|---|
| a function of the guest, called by name | 1.6 | 0.6 | 2.5 |
| a jump to one by name (`b`) | 0.3 | 0.2 | 0.3 |
| a call through a pointer (`a64_go`) | 5 | 3 | 7 |
| a jump through a pointer (`br`), or to a stub of another module | 6 | 4 | 7 |
| the same, out of a function with resume points | 8 | 5 | 13 |
| a host function without arguments | 9 | 3.5 | 11 |
| with four, one a `float` | 10 | 4 | 13 |
| with ten, two of them on the stack | 12 | 5 | 18 |
| with a matrix by address that gives one through x8 | 10 | 6 | 20 |
| a host function while the guest flushes small numbers to zero | 9 | 14 | 12 |
| the guest from the host (`a64_call`) | 15 | 4.5 | 18 |
| `a64_start` | 16 | 4 | 19 |
| a jump to a resume point in the function that waits, or one below it | 1,100 | 1,700 | 10,000 |
| the same over ten functions | 3,000 | 4,600 | 11,000 |

| `A64Code::find` alone | Linux x64 | Linux arm64 | Windows x64 |
|---|---|---|---|
| one of 256 functions, of the guest or the host | 5 | 3 to 5 | 4 to 9 |
| one of 20,000: more than the 1,024 that a thread keeps | 26 | 64 | 66 |
| any of 357,000 in 13 modules: in no cache of the processor either | 100 to 280 | 220 to 250 | 470 to 760 |
| to attach a module of 250,000 functions, 64 MB of code | 8 ms | 3 ms | 4 ms |

- Before each thread kept its last answers, one of 256 took 12, 15 and 19, and a call through a pointer 16, 7 and 10.
- Any change of an `A64Code` makes all threads ask the table again. The table takes 8 bytes for each 128 of code; those of modules that went stay, since they may come back.
- A resume point is a C++ exception. A game that uses `longjmp` or C++ exceptions for errors does not notice, one that throws a thousand times in a frame does.

## Accepted and ignored

`A64Host::yield` of the default host only clears `attention`: with one host thread for each of the guest's, the system does the rest.

## Missing

- 32-bit titles (`v8a32`), and host functions for them.
- `long double` in a call: 128 bits on the console. A host function may take `unsigned __int128` and convert it; nothing here does.
- Coroutines and fibers that the guest switches by itself. The console's own threads are host threads here, but code that saves one stack and loads another goes back to functions that wait on no
  host stack, or on the wrong one, and that is the stop of the third row above. Until then the bridge puts a host function in place of the switch (`A64Code::set`), which changes host fibers.
- One module at two addresses at a time, for two processes in one program: its code has one `<name>_image`.
- A guest that unloads a module while another of its threads runs in it. On the console it crashes as well.

## What differs from the console

- A host function leaves the flags and x1 to x18 as they were, where a real one leaves anything.
- The registers that a callback has to keep (x19 to x28, d8 to d15) are not compared after `a64_call`. The stack pointer is.

## Tests

Each runs in CI on Linux (x64 and arm64) and on Windows. The Android compiler builds the library, not the tests. No code that an SDK compiled ran on it yet: the guests are written with the tests' assembler.

| Test | What it checks |
|---|---|
| `test_a64_abi.cpp` | one host function for each rule, called with registers and a stack set by hand as the standard says, with rubbish in every bit that does not count |
| `test_a64_abi_call.cpp` | the way back: what `a64_call` puts into registers and on the stack, results of each kind, pointers to members, a call through both |
| `test_a64_abi_varargs.cpp` | `...` in registers and on the stack, structures, `va_list` as the guest makes it, a callback between two arguments |
| `test_a64_run.cpp` | the table against a plain search for every byte, with every density of functions; modules that come, go and move, host functions in place of guest ones, what a thread remembers after each of these; backtraces of good and broken stacks; `A64ThreadEnd` through three host functions; the texts of stops |
| `test_a64_run_threads.cpp` | eight host threads in guest code while another attaches and detaches a module, and modules that are published to them |
| `test_a64_run_float.cpp` | which mode the processor is in: guest, host, nested, after a C++ exception, after a host function that left its own |
| `test_a64_run_cost.cpp` | the numbers above, against limits that only a search through the whole list would reach |
| `a64/landing` | recompiled: a recursion of up to 12 functions with a landing pad each, an unwinder written for the test that brings it to every one of them, with host functions in between that hold something; `setjmp` and `longjmp` over two levels |
| `a64/plt` | recompiled: two modules that call each other 1,000 deep through stubs and slots, a weak import that is 0, one that nobody has and stops with its name, a module that goes and comes back elsewhere |
| `a64/tail` | recompiled: ten million jumps of each kind, and where the host's stack is before and after |

After [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd0`, MIT: that a table over the code answers faster than a hash, and that host functions have addresses of their
own. The code is written anew. [seedds/nxnative](https://github.com/seedds/nxnative) `67b5e6d`, MIT, was read and has nothing of this kind.
