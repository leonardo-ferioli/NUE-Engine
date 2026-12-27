# legacy_x86: 32-bit x86 translated to C++

The processor of the Xbox (a Pentium III: integer core, x87, MMX, SSE) as a static recompiler and the run time its output needs. It knows no console: a loader
turns an executable into a program folder, and what the machine around the processor does is a class that the console's bridge writes.

```
 loader of a console -> program/ (program.txt, image.bin) + recomp.toml -> nue_x86_recomp -> C++ -> compiled with the game, linked with nue::legacy_x86
```

Option `NUE_WITH_LEGACY_X86`; needs clang and a 64-bit host. Origin of what is not ours: [docs/THIRD_PARTY_X86.md](../../../docs/THIRD_PARTY_X86.md).

| Folder | What it is |
|---|---|
| `include/nue_legacy/x86/` | the contract: `context.h` (registers), `flags.h`, `memory.h`, `calls.h`, `resume.hpp`, one header of helpers per family of instructions, all reached by `code.h`; `machine.hpp` (hardware, ports, faults), `function_table.hpp`, `module.h`; `host_call.hpp` (host functions with the guest's conventions, and calls the other way); `fiber.hpp`; `program.hpp` |
| `runtime/` | the library `nue::legacy_x86` |
| `analyse/` | Zydis behind one class, functions and their bodies, jump tables, functions only a pointer names, exception tables, which flags are read |
| `recomp/` | the configuration, the emitter with a file for each family of instructions, the files it writes |
| `tool/` | `nue_x86_recomp` |
| `tests/legacy/x86/` | an assembler over Zydis's encoder (`asm.hpp`), a bare machine for recompiled functions (`guest_host.hpp`), and a folder per guest |

## Recompile

```
nue_x86_recomp recomp.toml
```

```toml
[main]
program = "program"         # folders, relative to this file
out = "code"
include = ["found.toml"]    # files read before this one: lists grow, single values and entries for the same address are this file's
files = 16                  # the code is cut by address into so many files
comments = true             # the guest's instruction above each statement
allow_unresolved = false    # true: what cannot be translated stops the game when it gets there, instead of the tool
report = "found.toml"       # what the analysis found, to be frozen with include, or corrected
seen = "seen.txt"           # addresses that a run called and nobody knew (BridgeConfig::seen)

[memory]                    # of the console: its bridge has the values
high = 0xF0000000           # from here on an address may be hardware
no_hardware = [[0x11000, 0x200000]]     # code that never touches it through a register: faster

[analysis]
pointers = true             # functions that only data names
gaps = true
data = [[0x34000, 0x34100]] # inside a code section
host_functions = [0x51230]  # replaced by the port: Exports::callback, or FunctionTable::set at that address
no_return = [0x60010]
resume = []                 # places to go on at after an exception, if the tables do not say. They belong to the function whose body leads there
setjmp = [0x61000]          # functions that work like setjmp, if they are not recognised

[speed]
live_flags = true
registers_as_locals = false

[[function]]
address = 0x12340
size = 0x80                 # may be left out. With it the function is what it reaches of these bytes, and what it leaves to is called
found = "pointer"           # in reports: why. Without it the function cuts those that run into it, as one that is called does
[[jump_table]]
at = 0x12380                # the jmp
targets = [0x12390, 0x123A0]
bytes = [[0x123C0, 0x123C8]]    # the table itself, which is no code
[[x87]]                     # takes or leaves values on the x87 stack
address = 0x70000
entry = 1
exit = 0
```

The tool ends with an error when an instruction or a jump could not be translated, and lists each one. Its last line counts the functions by the reason they were found, and
the bytes of the code sections by what they turned out to be: what was not reached is where a missing function is.

## How functions are found

1. From the entry point, the program's own list, `[[function]]` and `seen`, along every branch, call and jump table (`analyse/discovery.cpp`). What was reached is known for
   certain, and later guesses never contradict it.
2. Functions whose every path ends in a call or jump that does not come back (`no_return.cpp`). When there are new ones everything begins again: what the compiler put behind
   a call of them is not code.
3. Immediates of `push` and `mov`, arrays that instructions use, rows of addresses in data sections, single words (`seeds.cpp`); then code behind padding that nothing names;
   then addresses that point where nothing looks like a beginning. A guess has to read as code of this processor to its last path (`guess.cpp`).
4. A function's body is what it reaches without entering another that is called (`functions.cpp`). A function found by a guess gets a copy of its code and cuts nothing.

A jump table ends where the comparison before the jump says (`trace.cpp` follows the index back through copies, sums, masks, `neg` and variables); when nothing says it, or
something jumps past the comparison, where its words stop being addresses of code or the next table begins. The generated `switch` is over the address, so an entry that is
missing goes through the function table, and an address nobody knows lands in `seen`.

## Exceptions

The handlers of the C run time are in the program and are translated like the rest; the console's bridge has only the kernel's part, the walk of `fs:[0]` and the unwind.
What the recompiler adds are the places where control goes on without a call (`analyse/exceptions.cpp`):

| Found by | Ordinary functions | Places to resume at |
|---|---|---|
| a scope table, from the frame that `mov fs:[0], esp` closes or from a call of a helper that builds one (`__SEH_prolog`) | filters, `__finally` blocks | `__except` blocks |
| `FuncInfo`, from the handler that such a frame or helper (`__EH_prolog`) names, or from any `mov eax` of one | catch blocks, what undoes a state | the address a catch block returns |
| a call of a function that saves the registers of its caller, the stack pointer and its return address where its argument points; `setjmp` of the configuration | | the instruction behind the call |
| what `throw` pushes about its object | destructor, copy constructors | |

Helpers and `setjmp` are recognised by what they do, never by a name or exact bytes. A place belongs to the function that installs the frame or makes the call; one of a `try`
inside a catch or `__finally` block belongs to that block too. Its function is a copy of the code from there on, so a loop around a `__try` or a `setjmp` is there twice.

Not there: a `longjmp` that returns through `ret` with a return address it wrote on the stack (Microsoft's and nxdk's jump), a `setjmp` that is called through a pointer, frames
with the encoded tables of later compilers (`_except_handler4`), and switches of stacks written by hand, which the port replaces (`host_functions`).

## How it works

- One C++ function per guest function, `void game_00012340(X86Context& ctx, uint8_t* base)`. A guest address is `base + address`, computed in 32 bits first.
- **Return addresses are real**: a call pushes one on the guest's stack and calls the host function; `ret` pops and returns. Code that reads or moves them
  (`__SEH_prolog`, `_alloca_probe`, `call $+5`) works as it is.
- Registers live in the context, flags in locals. Between functions the flags pass through `ctx.eflags`.
- Calls through pointers, imports and functions the port replaces go through one table of addresses.
- An address from `high` on goes to `Machine::read` and `write`, or to the second view of memory.
- Control that does not nest (`__except`, `catch`, `longjmp`) is a C++ exception that the owner of the place catches: `resume.hpp`. Functions without such places are not
  touched by it, and a call through the table asks nothing more than before.
- At each backward branch the compiler reads memory again, and the machine may run something else (`X86_SAFEPOINT`).

## Coverage

| Part | State |
|---|---|
| `mov movzx movsx lea xchg(registers) cbw cwde cwd cdq bswap nop`, `add adc sub sbb cmp inc dec neg`, `and or xor not test`, `call jmp jcc ret setcc cmovcc`, `push pop leave` | implemented |
| Everything else | missing: the tool names it and fails |
| Functions from the entry point, direct calls, the configuration, `seen`, the report | implemented |
| Jump tables of `switch`: direct, two levels through bytes, a negative index, a displacement beside the first entry, `mov` and `jmp r`; a computed jump into a run of one-byte instructions | implemented |
| Functions that only data, an immediate, an array among the code or nothing names; functions that do not come back | implemented |
| `__except`, C++ `catch`, `longjmp`; what only exception tables name | implemented |
| Live flags | missing |

## Differences from the processor

- AF after a logic instruction is 0; the processor leaves it undefined.
- `cpuid` answers as the console's Pentium III on every host, `rdtsc` counts 733,333,333 per second of the host's clock.
- Code that writes code is not followed.

## Tests

`ctest -R nue_test_legacy_x86`. `runtime`: function table, conventions, resuming, fibers, program folder. `tool`: bodies of functions, what is refused.
`analysis_*`: programs assembled by the test with the exact lists of their functions, bodies and tables; the report given back; four megabytes of code against the time; and
`analysis_guest`, recompiled and run.
`first`: a guest assembled by the test, recompiled, compiled and run.
`exceptions_*`: a guest with every kind of frame, in place and through helpers, under handlers and a small kernel of the test: blocks in the right order and in the right
activation, a throw from inside a continuation, a try inside a catch and inside a `__finally` block, a divide by zero, a host function between throw and target, `longjmp` into
three activations of one function and into one that is over, and loops of 100,000 rounds that must not make the host's stack deeper. `exceptions_places`: the exact list of
places, owners and functions, also with the tables among the code, and tables that are none. The handlers and `setjmp` of the console's own C run time were not at hand: that
theirs are recognised is known from their description only.
