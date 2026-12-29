# Guest registers in local variables

Recompiled code keeps the guest's registers in the context, a struct in memory. A compiler cannot keep `c.r[0]` in a register of its own for long, because every call and
every store of the guest might touch it. This pass gives the registers that a function uses most a local variable each, and copies between the two only where somebody else
could look. It works on the finished text of a function, for both sets of instructions, after the emitters: `registers_as_locals`, `vectors_as_locals` and `calls_change` of
the options file ([README.md](../../README.md), "Speed").

```cpp
A32_FUNC(game_08001000) {
    [[maybe_unused]] uint32_t r4_ = c.r[4]; [[maybe_unused]] uint32_t r6_ = 0;
    r4_ = r4_ + 1;
    c.r[4] = r4_; A32_CALL(game_08002000, 0x8002000u, 0x800100Cu); r4_ = c.r[4];
    r6_ = r4_ + r4_;
    c.r[6] = r6_; A32_RETURN(c.r[14]);
}
```

## How

1. `text.cpp` cuts the text into words and signs, `graph.cpp` into statements, with an arrow from each to all that can follow it: labels and `goto`, blocks, `if`, `switch`,
   `for`, `try` with one `catch`. The emitters write nothing else.
2. `scan.cpp` works out for each statement which registers it reads and writes, and what the macros and functions in it do to the rest. That comes from a list for each set
   (`a32/passes/locals.cpp`, `a64/passes/locals.cpp`): this macro shows every register to others and brings new values for every register, that one writes the flags, that
   one goes to memory.
3. `locals.cpp` follows two questions along the arrows, for all registers at once. Forward: could the local differ from the context here? Backward: will this value be read
   again? A register is stored before a statement that others see if the first is true, and loaded behind a statement that changes it if the second is.
4. Each register has a balance: what its uses would save, less what its loads and stores cost, everything inside a loop eight times as much. What a guest does only when it
   stops, waits or meets a device counts a sixty-fourth. The registers that save most are kept, up to the number in the options; one that saves nothing stays in the context.

## The list is closed

A name that begins with `A32_` or `A64_` and is not in the list, a function that is given the context and is not in it, a field of the context that nobody described, a kind
of statement that the reader does not know, a register written in a statement that others see: each of these ends the work on that function. It stays exactly as it was,
which is right and slower, and a note of the tool names the reason (`--stats` counts them). **Whoever adds a macro or a function that takes `c` to an emitter adds it to the
list**, with a line in `tests/legacy/arm/test_tool_locals.cpp`.

## Who sees the registers, and when

| | stored before | loaded behind |
|---|---|---|
| calls | everything that changed; by the convention not the flags | all that is read again; by the convention only what a callee may change |
| tail calls, jumps, returns | everything that changed; by the convention not the flags of a return | |
| system calls, coprocessors, mode changes, the kernel's registers | everything that changed | all that is read again |
| `A32_POLL` | everything that changed, once the time is over | all that is read again, likewise. While there is time left, neither costs anything |
| a write of FPCR or FPSCR | everything that changed | all that is read again: see below |
| stops | everything that changed | |
| 32-bit code with paged memory: a load or store | everything that changed, if the address belongs to a device and not to memory | |
| 32-bit code: exclusive accesses that check their address | everything that changed, if the check fails | |
| the place where a `longjmp` or an exception lands (`catch (const A64Resume&)`) | | all that is read again: the context has what the jump put there |

A handler of a device gets the registers but cannot change them: a processor's bus cannot either. Flat memory and the memory of the Switch are the host's, and nobody hears of
an access: **what a debugger or a crash report finds in the context after a fault there is as old as the last call.** To look for such a fault, build without the options.

## The calling convention

`calls_change = "convention"` takes the ARM procedure call standards at their word: a callee returns `r4` to `r11` and `r13` (64-bit: `x19` to `x29`, `sp` and the lower halves
of `v8` to `v15`) as it found them, and nobody reads the flags of the caller or of the callee (Q of 32-bit code stays: it is meant to last). Then these registers are not
loaded again behind each call. Compilers keep to it, people who write in assembly often do not: the BIOS calls and the sound mixers of handheld games, code that hands its
result over in the carry. The option is right for a program that is compiled code throughout, and one function that breaks the rule shows as a value that is wrong in its
caller. The host's own functions must keep to it as well; those behind `A64Host` and the system calls of 32-bit code may change what they like, as before.

One thing the compiler cannot see: the callee may have changed the rounding mode, or whether small numbers are flushed (`fesetround` does nothing else). The mode is that of the host's processor, and of two equal
calculations with a call between them a compiler keeps one. So a function that calculates with floating point loads everything again behind its calls, convention or not. The same holds for a function that
writes the mode itself.

A register that the callee has to save is stored before the call all the same, because the callee saves it by writing it to the stack, from the context.

## Vector registers and flags

A vector register is `unsigned __int128` in the context and a vector type (`A64Local`) here, so that the compiler keeps it where vectors are kept and not in two general registers.
The four flags of 64-bit code count as one register. Its locals are N, Z, C and "less", which is N != V: `cmp x0, x1; b.lt` becomes a comparison of two numbers to the
compiler. The flags of 32-bit code are six registers of their own, because its emitter writes only the ones that somebody reads.
