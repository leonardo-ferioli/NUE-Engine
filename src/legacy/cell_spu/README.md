# The SPUs of the Cell

Programs of 128 registers and 256 KiB of local store, recompiled to C++ or interpreted. A program may load, overlay and patch its own code, so nothing here goes by an address alone: what lies
in the local store decides what runs.

| Where | What |
|---|---|
| `decode/`, `interp/`, `include/nue_legacy/cell_spu/ops*` | the instructions: table, operations, interpreter. See [interp/README.md](interp/README.md) |
| `include/nue_legacy/cell_spu/context.h`, `code.h` | an SPU as recompiled code sees it, and the macros that its output uses |
| `include/nue_legacy/cell_spu/host.hpp` | what a program asks of the machine around it: channels, stop, halt, events. The console implements it |
| `include/nue_legacy/cell_spu/runtime.hpp`, `runtime/` | this document: the images of the process, `run()`, the program file |
| `analyse/`, `recomp/`, `tool/` | the recompiler `nue_spu_recomp`, with a README of its own when it is there |

## Running a program

```cpp
alignas(128) uint8_t ls[kLocalStore];           // filled from the segments of read_elf()
SPUContext ctx;
reset(ctx, ls, host, elf.entry);                // then ctx.user, and the arguments in ctx.r[3] ...
while (run(ctx) == kStopped) { ...; ctx.leave = kStay; }
```

`run()` goes by `ctx.pc`, again and again until `ctx.leave` is set:

| What lies at `pc` | What happens | What it costs |
|---|---|---|
| an image that is bound, with a function there | the function is called. It returns when control leaves it | a table lookup |
| the same, after `ctx.image_changed` has moved | the image's bytes are compared first | one `memcmp` of the image; with a hash only, one XXH3 of it |
| an image without a function there | the interpreter, up to the next place that has one | |
| an image that was not bound | one of the last eight that ran here, if its bytes are there; else the registry is asked | |
| nothing that anybody has translated | the interpreter, until `pc` leaves this piece of code, something is written, or 4096 instructions are over. Then it looks again | the registry is asked about a piece when its instructions have changed, when an image was registered, and else after 4096 instructions of it if something was written meanwhile |

- **A call that does not come back** to the instruction after it (a longjmp, a task switch, a stop in the middle) unwinds to `run()`, which goes on at `ctx.pc`. Calls that do come back
  stay among the recompiled functions.
- **Interrupts** are taken between two functions, when they are allowed and `SPUHost::event_pending` says so. The interpreter takes them after branches and channels as well.
- **`ctx.leave`** may be set by another thread at any time; the program ends at the next channel, stop, return to `run()`, or interpreted instruction. `run()` never writes over it, but for `kReload`,
  after which it goes on by itself. Recompiled code that neither uses a channel nor returns does not notice: a loop without either has to be ended some other way.
- **The floating point of the thread** is as an SPU wants it while `run()` lasts, also in the host's calls, and as it was afterwards (`FloatMode`). A host that computes with rounding of its own sets it itself.

## Registering images

`add_image(const SPUImage&)`, from any thread, at any time; what the image points to has to stay. `nue_spu_recomp` writes the structure.

- An image with an **address** is compared at that address. A **relocatable** one is found at any quadword of the local store; `ctx.base` says where, and is 0 for the others.
- Several images may have the same address: overlays, or versions of one program. The bytes tell them apart. Where more than one is right, one that has a function at `pc` comes first, then the longer one.
- `bytes` may be null, for a port that must not carry the console's code: the hash alone is compared then. A relocatable image without `bytes` should have `start`, the hash of its first 16 bytes. Without
  it, it is only found where `pc` is one of its functions, and each question costs a hash of the whole code.
- `[address, address + size)` must hold no data that the program writes to. As soon as it did, the image would not be there any more.
- An image that contradicts itself is refused, with an error in the log that says what is wrong: another version, code outside of the local store, a function outside of the code, bytes that do not have the hash.

## When code changes

`code_written(ctx, address, bytes)` after everything that may have changed code: a DMA transfer into the local store, another processor that writes there. The interpreter calls it for `sync`, and
recompiled code has to do the same. While an image runs, what does not touch it is not counted, so data that arrives costs nothing. A thread that is not the one that runs the program says
`(ctx, 0, kLocalStore)`, as it cannot know what runs. A host may set `ctx.leave = kReload` instead.

A program that patches itself and does not say `sync` is right in the interpreter, which looks at every word, and wrong in recompiled code, which cannot know. The Cell's documents demand the `sync`.

## Which programs are not translated

- `missed()`: each piece of code that `run()` had to interpret, with its address, size, hash, and how many instructions of it ran, the busiest first. A piece is what can be reached from the place where the
  program came in without a branch to a register. The hash is of its bytes as they lay there when it was met first, so it is the same in every run of a game unless data between the instructions differs.
  There are at most 4096 entries; what comes later is counted in one with address, size and hash 0.
- `NUE_SPU_TRACE=1` in the environment: a line in the log (tag `cell_spu`, level INFO) for each image that runs and for each piece without a translation, once. Without it, only the first piece is named.
- `set_interpreter_only(true)`: everything is interpreted, by the interpreter of `interp/`, and not counted as missed. The same program both ways has to come to the same end.

## The program file

`read_elf()` reads ELF32, big-endian, for machine 23, from its program headers alone. Type 1 is copied, and what is larger in memory than in the file is filled with zeros; type 4 is the note with the name.
Everything else is refused, as the console's kernel does: another type, a header or bytes outside of the file, a segment outside of the local store, an entry that is no address of code, a program without bytes.
Segments that overlap are accepted, in the order of the file: overlays are linked that way. An entry outside of all segments is accepted as well: something else may bring that code.

`elf_size()` finds the end of a program that lies inside a PPU image: of its segments, and of its sections if the table is still there.

## Implemented, accepted and ignored, missing

Everything `runtime.hpp` declares is there. Nothing is accepted and ignored.

- The recompiler is not part of this. Until it is there, no image exists but those that the tests write by hand, and every program of a game is interpreted.
- `run()` keeps the image that is bound for as long as `pc` is inside of it. If a second image, of a part of the same code, has a function where the first has none, the first is interpreted there.
- Two programs with the same reachable instructions and other data behind them are only told apart after up to 4096 interpreted instructions when the first is unknown and the second is not.
- An interrupt waits until recompiled code returns to `run()` or checks for it itself. The console may take it between any two instructions.

## Tests

| Test | What |
|---|---|
| `nue_test_legacy_cell_spu_runtime` | one program (a mailbox, a function that calls itself with frames on the stack, a hash) with each of the 512 choices of nine places that are translated: registers, local store, FPSCR, `pc` and outputs are those of the interpreter alone; what `missed()` counts, to the instruction; calls that come back elsewhere, a stop inside two calls, and going on after it; interpreter only; `reset()` |
| `..._runtime_dynamic` | a function that is overwritten while its caller runs, and put back; programs that take turns at one address, one of them unknown; a relocatable image at three places; a program that changes itself; `kReload`; an image registered while its program runs; what `code_written()` counts |
| `..._runtime_host` | the floating point of the thread, in the program, in the host's calls and afterwards; four threads while a fifth registers images; endless programs ended from another thread; interrupts |
| `..._runtime_trace` | each line of `NUE_SPU_TRACE` is there once |
| `..._registry` | five hashes that a second implementation of XXH3 gave; images told apart, at the edges of their code and of the local store, with and without bytes; every reason to refuse one; 800 images from four threads while two others look |
| `..._elf` | a program that is read, loaded and run; 25 kinds of damage; the file cut off at every length; 200,000 files with bytes at random, of which none that is accepted leads outside; overlays, notes, sections |

The translated functions in them are written by hand, as `nue_spu_recomp` would write them. No program of a game was run.

**Where they ran.** In CI (`legacy-ppc`, commit `be11968d`) on Linux x64, Windows x64 and Linux ARM64, and on Linux x64 with this module built by itself: all six passed. For Android ARM64 the module
compiled, and nothing ran. What it costs was not measured.
