# Registers in variables: `--fast`

`Config::registers_in_locals`, off by default. `recomp/emit_function.cpp` writes a function as always and hands its text to `recomp/locals.cpp`, one piece per instruction, which writes it again: the
registers and flags of the function are in C++ variables, and the context gets them only where somebody else can look at it.

```cpp
X64_FUNC(title_00001040) {
    X64Context own;                                             // nobody outside ever gets its address
    // 1040  add rdi, 0x10
    own.r[7] = c.r[7];                                          // read for the first time
    { const uint64_t a = own.r[7], b = 0x10ull; own.r[7] = x64_add<uint64_t>(own, a, b, 0x0); }
    // 1044  call 0x2000
    c.r[4] = own.r[4]; c.r[7] = own.r[7];                       // what is newer here than there
    x64_push64(c, title_image + 0x1049ull);
    title_00002000(c);
    // 1049  add rax, rbx
    own.r[0] = c.r[0];                                          // the callee may have changed it; rbx it had to give back
```

Why a whole `X64Context` and not a variable per register: the helpers that set flags take the context, and they are the same ones in both modes. They are always inlined, so the address of `own` does
not leave the function and the compiler takes the structure apart into registers, the parts that nobody uses included. A name that is not in the table of inlined helpers (`kInlined`) gets the real
context with everything in it, so a new helper is right from the first day and fast once it is in the table.

## What is where

| | |
|---|---|
| `r`, the lower and the upper half of each `v`, the six status flags, `df` | in `own`: 55 variables, each followed on its own |
| MXCSR, the x87 unit and MMX, `fs_base`, `gs_base`, what the run time keeps | in the context, always |
| A function with resume points (landing pads, `setjmp`) | as without `--fast`: whoever comes in from the side has nothing but the context |

For every instruction the pass knows what it reads, what it writes for certain and what it may write: general registers from the text, vectors and flags from the decoder, because the name of a helper
does not say it. Then two passes over the function: which variables are newer than the context (forwards), and which have to be there (backwards). A copy into `own` stands where a variable is read
first, or on the way into a place where other ways bring it; a load too many costs nothing, the compiler drops what nobody reads. Copies into the context are exact, since the compiler has to keep
those.

**Before** a call, a return, a jump to another function, a trap, a system call, `ldmxcsr` and its kind, and a helper that takes the context (x87, `div`, AES, `rep movs`, `cpuid`): everything that
is newer goes to the context. Flags only when somebody reads them there, as the liveness of flags has it (`flags_dead_at_calls`, `flags_cross_calls`).

**After** a helper only what it changes is read again. After a call:

| | general registers that stay in variables | vectors |
|---|---|---|
| System V | `rbx rbp r12`-`r15` | none |
| Windows | the same, `rsi rdi` | the lower halves of `xmm6`-`xmm15`, only after a direct call of a function that cannot change the rounding |

`rsp` is read again after every call: a function that switches stacks comes back with another one. A direct call does not rely on the convention alone. `CalleeChanges` (`recomp/output.cpp`) works out
for the whole image which of these registers a function really gives back: code written by hand often does not, nor does the part of a function that a compiler moved away, which restores what the other
part saved. Calls through an address, imports and the host program are trusted for the general registers.

Vectors and the rounding: the compiler does not know that a call can change what an addition gives (`system.md`), so it would be free to calculate a sum again behind the call instead of keeping it.
Reading it back from the context leaves it no choice.

A jump to another function stays one on the host too (`X64_TAIL`, clang's `musttail`): the variables are stored first, and nothing of the frame is needed any more.

## What it rests on, and its limits

- The value of a flag that the manual calls undefined can be another one than without `--fast`. So can the general and vector registers be after a host memory fault in the middle of a function: the
  context then has what was stored last. A port that repairs faults and shows the title its registers leaves the option off for that function's image.
- `CalleeChanges` believes a function that saves a register at the start and restores it on one of its ways. No compiler writes one that does it on some ways only.
- An indirect call into code written by hand that does not give back a register of the table is wrong with `--fast` and right without. There is no list of exceptions for it in the configuration yet.
- An integer that stays in a variable over a call that changes the rounding, and is converted to a float after it, could in theory be converted before it. Inside one function `ldmxcsr` rules that
  out: everything is read again behind it.
- Not done: storing before a call only what the callee reads, and after a return only what the caller reads. The flags have that analysis for the whole image; registers do not, so a call costs as much
  as without the option.
- A declaration of the generated functions as `static` was left out: `X64_RESTRICT` on the parameter does not change the type, and calls inside an image already go straight to the function.
- Without optimisation every function has 832 bytes of variables on the host's stack and copies them one by one: the option is for optimised builds.

## `plain_memory`

On ARM64 a load of guest memory is an acquire and a store is a release. A function in the configuration's `plain_memory` asks for no order at all; with registers in variables that is what is left of the
cost of a loop over memory (see the numbers). It is for functions that work on memory of their own: decompressors, mixers, skinning.

## Tests

`tests/legacy/x64/fast/`; all of it runs on Windows, Linux x64 and Linux ARM64.

- The guest of `pipeline/` and every case of `instructions/`, translated again with `--fast`, with the same test sources. x86-64 hosts compare with their processor, ARM64 with the ordinary
  translation, which the job `compare` holds against a processor.
- `sequences`: 500 random functions, half System V and half Windows, by both translations from the same 1000 states each: registers, vectors, flags that have a value, x87, memory, the stack and traps
  have to be the same, and a host function called in the middle returns a hash of everything it can see. In them: branches, loops, switches, early returns, tail jumps, frames of six kinds, functions
  that do not give registers back, cold parts, flags that cross calls, other roundings, and about 250 different instructions. The first run found what no single instruction can show: after
  `rep movs` and its kind the pointers were not read again. Addresses are part of the states and the system chooses them, so two runs are not the same; a failure prints the function, the state and
  the registers. An ordinary translation that is wrong in the same way is not seen here: for that there are the cases of `instructions/`.
- `text`: no function of all these is one that the pass gave up on (it then writes the reason into the function and leaves it as it was).
- `benchmark`: below.

Not tested: a real title with the option on, a function of several thousand instructions, `xrstor` among other instructions (`fxrstor` is), and how much longer the compiler takes.

## Numbers

Of CI run 52430643099 (28 December 2026), the best of five times in milliseconds: ordinary, with `--fast`, with `--fast` and `plain_memory`. The machines are shared runners of GitHub, other work runs
beside this, and which processor one gets changes: six runs on Linux x64 gave from 2.9 to 4.1 for `integers` and from 0.96 to 1.29 for `calls`. Differences of a few hundredths mean nothing.

| Loop | Windows x64 | Linux x64 | Linux ARM64 |
|---|---|---|---|
| `integers`: arithmetic over an array | 43.5, 13.2, 13.3 (3.3 times as fast) | 44.0, 14.0, 14.0 (3.1) | 52.2, 39.2, 9.8 (1.3; 5.3 with `plain_memory`) |
| `floats`: SSE over arrays | 12.4, 11.3, 11.4 (1.1) | 12.6, 11.2, 11.2 (1.1) | 7.8, 6.7, 6.7 (1.2) |
| `calls`: recursion that does little else | 15.6, 15.2, 16.3 (1.0) | 16.0, 15.9, 15.9 (1.0) | 12.1, 12.7, 12.7 (0.95) |
| `jumps`: two functions that jump to each other | 9.5, 9.9, 9.6 (1.0) | 9.6, 9.6, 9.6 (1.0) | 5.9, 5.9, 5.9 (1.0) |

The processor of both x64 machines was an AMD EPYC 7763. Integer loops gain most; float loops and functions that do little but call gain little or nothing; on ARM64 the order of memory costs this loop
more than the registers do.

The likely reasons, which nobody has measured: in the integer loop every register and flag went to memory and back in every turn, while in the float loop most of the time is the arithmetic. A register
that stays in a variable over a call costs the host a save and a restore, about what the load it avoids would have cost, and scratch registers are still stored before a call although nobody reads them.
