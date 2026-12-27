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
| `tests/legacy/x86/` | an assembler over Zydis's encoder (`asm.hpp`), a bare machine for recompiled functions (`guest_host.hpp`), and a folder per guest; `insn/`: every instruction against the processor; `c/`: programs in C |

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
3. Immediates of `push` and `mov`, what a variable or an array that code calls through holds from the beginning, rows of addresses in data sections, single words
   (`seeds.cpp`); then code behind padding that nothing names, be it `int3` or the long `nop`s of clang and so of nxdk; then addresses that point where nothing looks like a
   beginning. A guess has to read as code of this processor to its last path (`guess.cpp`).
4. A function's body is what it reaches without entering another that is called (`functions.cpp`). A function found by a guess gets a copy of its code and cuts nothing.

A jump table ends where the comparison before the jump says (`trace.cpp` follows the index back through copies, sums, masks, `neg` and variables); when nothing says it, or
something jumps past the comparison, where its words stop being addresses of code or the next table begins. The generated `switch` is over the address, so an entry that is
missing goes through the function table, and an address nobody knows lands in `seen`.

## Exceptions

The handlers of the C run time are in the program and are translated like the rest; the console's bridge has only the kernel's part, the walk of `fs:[0]` and the unwind.
What the recompiler adds are the places where control goes on without a call (`analyse/exceptions.cpp`):

| Found by | Ordinary functions | Places to resume at |
|---|---|---|
| a scope table, from the frame that `mov fs:[0], esp` closes, from one that `mov` fills before its address goes to `fs:[0]` (clang), or from a call of a helper that builds one (`__SEH_prolog`) | filters, `__finally` blocks | `__except` blocks |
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

Every instruction set of a Pentium III, by Zydis's names. "Compared": the recompiled instruction gave what an Intel or AMD processor gives (`insn`, below).

| Part | State | Compared with a processor |
|---|---|---|
| Moves, arithmetic, logic, shifts, rotates, bits, decimal, multiplies, divides with their faults, the lock forms, `cmovcc`, `setcc`, stack, `enter`, `leave`, flags as a value, `bound`, `into`, `int3`, `ud2`, `arpl` | implemented | all 111: 5,605 encodings, 179,360 runs |
| `movs stos lods cmps scas`, alone and with either `rep`, both directions, overlapping | implemented | all 15: 94 encodings, 18,800 runs |
| x87: every encoding from `D8` to `DF`, `fxsave`, `fxrstor` | implemented | all 93: 1,206 encodings, 40,609 runs |
| MMX with what the Pentium III added, `emms` | implemented | all 64: 1,187 encodings, 37,984 runs |
| SSE, `ldmxcsr`, `stmxcsr`, `sfence`, prefetch | implemented | all 49: 1,046 encodings, 33,472 runs |
| `jcc jmp loop loope loopne jecxz call ret`, and programs of several instructions | implemented | 4,384 programs, 105,760 runs |
| `cpuid`, `rdtsc`, `in`, `out`, `ins`, `outs`, `int n`, `cli`, `sti`, `hlt`, control and debug registers, `rdmsr`, `wrmsr`, `wbinvd`, `sgdt` and its kin, `smsw` | implemented: they go to `Machine`, or answer as the console would | no: ring 0, or another processor. `integer_system` and `ops_state` test them |
| Segment registers: `mov`, `push`, `pop`, `lds les lfs lgs lss` | implemented as storage | no: the selectors are the host's. Compiled in the guest of `integer`; `mov` to `ds` and `es` begins each program of FEX |
| Addresses of 16 bits in memory | implemented | `lea` against the processor; memory against the recorded 386 |
| `lar lsl verr verw iret rsm`, far `call`, `jmp` and `ret`, `call` and `ret` with the prefix 66, everything newer than SSE | missing on purpose: the tool names each one and fails | |
| Functions from the entry point, calls, jump tables, data, immediates, gaps; functions that do not come back | implemented | against the linker's map of three builds of the C programs: every function that something calls or names, and none that is not one |
| `__except`, `__finally`, C++ `catch`, `longjmp`, faults of the processor under handlers | implemented | the frames of clang in `c_*_exceptions`; those of Microsoft's compiler from public descriptions |
| Live flags, registers in locals, compare and branch in one | missing (`x86-speed`). The suites run a second time as soon as `live_flags` changes a function | |

## Differences from the processor

Flags and registers that the manual leaves open are not compared. What a program could see:

**x87** (`x87.h`)
- A register is a `double`: 53 bits at most, also where the control word asks for 64, and exponents up to 2^1024. Numbers with 64 bits (from `fld m80`, `fldpi`, a sine) are rounded
  when they are made, in the direction of the control word, as a store on the processor would round them. 64-bit integers keep their bits while they are only moved.
- Denormal, overflow, underflow and inexact never show in the status word, and C1 does not say how a result was rounded. After `fcomi` C1 is 0 as in the manual; a Xeon leaves it.
- `fsin fcos fsincos fptan fpatan f2xm1 fyl2x fyl2xp1` are accurate: of about 1,400 results 1 to 6 were one unit in the last place of a double away from the Intel and AMD processors that
  were asked. The last bits of a Pentium III are not known here.
- Instruction and data pointers of `fnstenv`, `fnsave` and `fxsave` are 0. An unmasked exception is delivered by `fwait` and by nothing else.

**SSE** (`sse.h`)
- `rcpps rcpss rsqrtps rsqrtss` give the float that is nearest. The processor's are within the 12 bits of the manual, and each processor has its own.
- The exception flags of MXCSR do not move, and no exception is raised. An address that is not a multiple of 16 is no fault. Of two NaNs either one may come out.
- arm64: a NaN that an operation makes is positive; flush-to-zero takes denormal operands for 0 as well. Everything else in the suites was bit for bit that of the x86-64 machine.

**The rest**
- AF after a logic instruction or a shift is 0, where the processor leaves it undefined. `ops_shift.h`, `ops_bits.h` and `ops_muldiv.h` say what the other undefined flags become.
- An access over the end of a segment is no fault: every segment has 4 GiB.
- The guest is in ring 0: `popfd` changes IF and IOPL. `cpuid` answers as the console's Pentium III on every host, `rdtsc` counts 733,333,333 per second of the host's clock.
- Code that writes code is not followed. A prefix that made a new instruction out of an old one (`tzcnt`, `lzcnt`, `xacquire`) is ignored, as this processor ignores it.

## Tests

`ctest -R nue_test_legacy_x86`. All of them ran in CI on Linux and Windows on x86-64, and on Linux on arm64 but for what needs an x86 processor beside it: `insn_*` runs there against the
record of an x86-64 machine, in the workflow at the end of this page, and `x87_processor` and `simd_processor` do not run.

| Test | What it checks |
|---|---|
| `insn_integer` `_string` `_x87` `_mmx` `_sse` `_sequences` | every encoding that Zydis knows of this processor, against the processor of the machine. See below |
| `c_sse_*` `c_x87_*` `c_plain_*` | nine programs in C, compiled by clang for i686 Windows at `-O2` with SSE, at `-Os` and at `-O0` without; recompiled; the same text as the same source compiled for the host: checksums, sorting, 64-bit integers, matrices, strings, function pointers, switches, conversions, and `__try` under a handler and a small kernel of the test. `_functions`: the linker's map |
| `runtime`, `tool` | function table, conventions, resuming, fibers, program folder; bodies of functions, what is refused |
| `analysis_*` | programs assembled by the test with the exact lists of their functions, bodies and tables; the report given back; four megabytes of code against the time; a guest that is run |
| `ops_*`, `integer_*`, `refuses` | the integer helpers against results computed another way; a guest with every integer instruction; what the tool says of a newer one |
| `x87_*`, `simd_*` | the helpers against integer arithmetic, tables and the host's own unit; every encoding of `0F`; guests |
| `exceptions_*` | a guest with every kind of frame, in place and through helpers, under handlers of the test: order, activations, a try inside a catch and inside a `__finally` block, a host function between throw and target, `longjmp`, loops of 100,000 rounds that must not make the host's stack deeper; the exact list of places. The handlers and `setjmp` of the console's own C run time were not at hand: that theirs are recognised is known from their description only |
| `first` | a guest assembled by the test, recompiled, compiled and run |

### Every instruction against a real processor (`tests/legacy/x86/insn`)

- `nue_x86_insn_driver` goes through all opcodes of one and two bytes with the prefixes that change them. Zydis says which exist, so none is forgotten: what is left out is named in
  `describe.cpp`. Each comes with registers, with several of 35 shapes of memory operand, and with constants where something happens. The tool itself translates them.
- `oracle/` is a 32-bit program without a C library that runs the same bytes at the same addresses, on Linux and on Windows, and writes registers, flags, an `fxsave` image, the
  changed words of a 64 KiB window and the vector of a fault. It needs clang and lld; a host that does not start 32-bit programs skips the tests, and in CI that is an error.
- `run.cpp` runs the recompiled ones from the same state. What may differ is a list of rules at the head of `compare.hpp`; nothing else may.
- `sequences`: 25 comparisons before each of the 16 conditions with something neutral between, 900 random programs of flags, 1,500 of x87, 700 of MMX and SSE, loops, calls and frames.
- Another machine's answers are taken from the folder in `NUE_X86_EXPECTED`: that is how arm64 is compared with a real x86.

The comparison found these, which every test before it had passed: `emms` left the stack pointer; `fst st(0)` and `fstp st(0)` did not notice an empty register; `fld st(i)` of an empty
register onto a full stack told two faults; `D9 D8+i` told one; `fldpi` and its neighbours, and 64 bits from memory, were rounded to nearest in every mode. The C programs found space
filled with long `nop`s and frames filled by `mov`; FEX's programs, functions that only a variable names; the recorded 386, that a string of bits with a 16-bit address goes round at 64 KiB.

### Outside suites (`.github/workflows/legacy-x86-suites.yml`)

They run when that file changes, not with every push. Read from a checkout, never copied.

| Suite | Result on 27 December 2026 |
|---|---|
| FEX, `unittests/32Bit_ASM`, 228 programs without the AVX ones | 195 end with the registers they should, none does not. 33 are left out by name: later instruction sets (9), selectors, tables and calls of Linux (8), code that is written at run time (7), the address of the last x87 instruction (5), `iret`, an operand of 64 bits, an argument `fyl2xp1` is not defined for, `popfd` in ring 3 |
| SingleStepTests/80386, recorded from an Intel 386EX in real mode, 24 tests of each file | 17,779 instructions from 756 of 941 files, turned into 32-bit mode: registers, flags and memory are the same in all. Left out: jumps, selectors and ports, exceptions, operands in two segments, a stack that goes round at 64 KiB, and a SIB byte with a scale and no index, where only the 386 scales the base |
| The answers of the x86-64 machine on arm64 | the same in every run that the rules above do not leave out |

To run them: `-DNUE_X86_FEX_DIR=<FEX>/unittests/32Bit_ASM` (needs nasm), `-DNUE_X86_80386_DIR=<80386>/v1_ex_real_mode` with its files unpacked; the tests are `suite_fex` and `suite_moo`.
