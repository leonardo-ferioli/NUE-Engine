# The chip: registers, FIFO, classes, display

`device/`, `fifo/` and the front end in `kelvin/` (`front_end*`, `batch`, `methods`). What a game writes comes in here as stores to registers and words in a pushbuffer, and goes
out as calls to `Renderer` (`kelvin/state.hpp`): a clear, a batch, a blit, a report, a picture for the display.

```cpp
auto renderer = nue::d3d11x::create_bgfx_gpu({...});            // or a NullGpu
gfx::Nv2a gpu(bridge, *renderer);
bridge.attach(kGfxBase, kGfxSize, gpu);
// SystemConfig::on_display_mode of the kernel goes to gpu.set_display, on_refresh_rate to gpu.set_refresh: without them there is no picture
```

`chip.hpp` holds the parts together. Each register block is a file; `nv2a.cpp` finds the block and turns accesses of one and two bytes into one of a register. The FIFO runs on a
thread of its own (`GfxConfig::threaded`) or inside the store that gives it work; the renderer is only ever called from where the FIFO runs. Registers are atomic words, and a
store that has to be over before the program goes on (taking the FIFO's access away, moving `get`) runs between two methods, on the FIFO's side.

## Registers

| Block | Act | Only remembered |
|---|---|---|
| PMC `000000` | id `02A000A2`, status and enable of the interrupts, software interrupt, `200`: a block that is switched off forgets everything (PFIFO, PGRAPH) | the other bits of `200`, `160` |
| PBUS `001000` | status and enable; `1800` the PCI configuration, device and class read-only | the rest of the PCI words, ROM and debug words |
| PFIFO `002000` | tables `2210` `2214`, mode, access bits of pusher and puller, put, get, reference, state, subroutine, status and enable, `3220` with its busy bit | time slices, `2508` and the size words, runout, cache 0, the words of cache 1, acquire and semaphore |
| PRMA `007000`, PCOUNTER `00A000`, PVPE `00B000`, PTV `00D000`, PSTRAPS `101000` | | all, without a line in the log |
| PVIDEO `008000` | start and stop, address, size, position, scale, pitch, colour key, status and enable | contrast, brightness, saturation, hue, limit, debug words |
| PTIMER `009000` | time, ratio, alarm, status and enable | |
| PFB `100000` | `20C` the size of the RAM, `410` the flush, which is always over | configuration, the eight tiled regions, compression of the depth buffer |
| PGRAPH `400000` | status, source and trapped method, context control and user, context pointer with load and store, `700` busy, `710` and `71C` the counters of the flips, `720` access, `750` `754` the window onto the constants, `B10` the fence, the bound objects | debug words, surface limits, tiles, interface words, the other memories behind the window |
| PCRTC `600000` | status and enable of the blank, `800` the address of the picture, `808` the line | `804` fetch size, cursor |
| PRMCIO `601000`, and the VGA ports at `0C0000` and `681000` | index and data of every group, the palette's three-step data port, `3DA` with the retrace bits | what they say: the kernel sets the mode |
| PRAMDAC `680000` | `500` the core's clock, which PTIMER counts with; `514` says that the clocks have locked | the other clocks, timings (as the kernel would have left them), general control |
| PRAMIN `700000` | 1 MiB: handles, objects, the records of the channels, contexts | |
| USER `800000` | put, get and reference of the channel in the FIFO | another channel's, in its record |

An address of a block that is in neither column is remembered and named once in the log for reading and once for writing. An address in no block is named the same way, and reads 0.

## The FIFO

Words: methods that go up and methods that stay, both jumps, call and return, one level deep. `get` moves on before the method runs. What stops it, and what lets it go on:

| Stop | Goes on |
|---|---|
| `get` is at `put` | a store to `put` |
| an access bit of `3200` `3220` `3250` `720`, or the mode without the channel's bit | the bit |
| a word that is no command, a return without a call, a call inside a call, `get` outside the memory object: bit 12 of `2100` and of `3220`, the number in the top bits of `3228`; `get` stays at the word | the bit of `3220` taken away |
| a NOP with a parameter: bit 20 of `400100`, the method and parameter at `704` and `708` | the bit acknowledged |
| an object of a channel whose context is not in PGRAPH: bit 12 of `400100` | the bit acknowledged, and the object is bound without asking again |
| the flip stall, while the two counters are equal | bit 1 of `40071C`, or a store to `400710` |

A pushbuffer that only jumps in a circle is a program that waits to patch the jump: without a thread it is tried again when the program looks at `get`, with one five times in a
millisecond.

## Methods

The 3D class, `97`: 1287 method numbers behind the 219 names of `kelvin/methods.hpp`, all of them known; `kelvin/methods.cpp` has the table.

| | |
|---|---|
| act | NOP, the flips, memory objects, clear, semaphore, reports, batches in their four forms, vertices by hand (31 methods by meaning, 5 by attribute number), uploads of programs and constants, the matrices and vectors that are rows of the constants too, a program run once |
| do nothing | wait for idle: nothing runs beside the front end |
| remembered, for the shaders, the textures and the draws | the other 653 |

The 2D classes: `62` surfaces, `9F` image blit, `4A` rectangles in two forms, `39` memory to memory, `19` clip rectangle, `12` and `72` beta, `44` pattern and fence act. `43`, the raster
operation, is remembered.

A method that is not known is remembered (3D) or left out (2D), counted, and named once: `class 97 method 1234 is not known`.

## Display

The blank comes 50 or 60 times per second of the machine's time (`DeviceHost::at`), with its interrupt while it is enabled. A picture goes to the renderer when its address
changes, when a flip is counted or the overlay moves; at most one between two blanks. The first change after a blank began goes out at once, which is where a game's routine makes it; of
the others the last one, with the first line behind the next blank, unless the routine of that blank has a newer one. After six blanks without any of this the picture is shown again each time:
the program draws into what is on the screen. Without a mode from the kernel nothing is shown.

## Missing

- **Hardware switching between channels.** Of a channel that is not in the FIFO the store to `put` is kept in its record, its bit in `2508` set, and it is said once. Nothing in the
  console's own software uses two.
- **The context's own layout.** Load and store move the channel word, the 136 program slots and the 192 constants. The registers of the 3D class have places in it that nobody has
  published; they stay in the front end over a switch, and a program that builds them in memory (pbkit does, with the console's reset values) has them ignored.
- **Notifications.** The memory object of `180` is resolved, method `104` is not known, and nothing is written into it.
- **Raster operations and blends of the 2D classes** beyond copy (3) and blend with beta (2): said once, done as a copy. The text and bitmap forms of class `4A` are not known; the pattern as a brush
  is remembered. A copy of class `39` that takes bytes apart does so in RAM; over memory that was drawn into it is said once.
- **The palette of the display** is remembered, not applied: a gamma ramp changes nothing on the screen.
- **Semaphores of PFIFO** (`3260` and following) are remembered.

## Where it differs from the console

- **No cache between pusher and puller.** `3214` and `2400` always say empty; methods that wait behind a stop are seen in `get`, which has not passed them. On the console up to 128 words lie
  in between, and `get` may be behind them.
- **`400700`** says busy while the FIFO works, and at rest when it is stopped, whatever has been given to the renderer's own card.
- **PTIMER** counts the core clock times the plain ratio of `9210` to `9200`; zero counts as one. The alarm looks at the low word only and comes again every 2^27 ticks.
- **The line** in `600808` goes on evenly through the machine's time, over 525 lines (60 Hz), 625 (50 Hz), or 1/24 more than the mode has; the blank begins behind the last line.
- **The source of an interrupt** in `400108` stays after it was acknowledged, until the next one: pbkit reads it afterwards.
- **Reports** have one type, the count of passing pixels; another one is said once and answered with the same.
- **A vertex program that is run once** (`1E90`) runs in the interpreter, with the constants as they are at that moment.
- **The rows of the lights** in the constants are not mirrored: whoever draws reads the methods.
- **A machine that stood still** for more than five blanks does not get the ones it missed.

Not measured on a console: whether the FIFO asks for the context at the binding, as here, or at the first method after it; and the values that registers have before the kernel starts.

## Where the behaviour comes from

nxdk (`lib/pbkit`, `lib/hal/video.c`, MIT) and what its programs expect; envytools (MIT) for the names and meanings of registers and methods; xemu (LGPL) for how several of them
behave, read and not copied. `docs/THIRD_PARTY_XBOX.md` has the commits.

## Tests

`tests/legacy/xbox/gfx`. `fifo` and `fifo_stops` run every case with the FIFO inside the store and again on its thread, `chip_bring_up` too; the others inside the store, which gives the
same order every time. All of them run in the workflow `legacy-x86`, on Linux x64 and arm64 and on Windows x64, and there without a card: what the `Renderer` of `draw/` makes of the calls
is not looked at here, and no game or program for the console has run on this chip yet.

| | |
|---|---|
| `chip` | every block answers, accesses of 1, 2 and 4 bytes, unknown registers, VGA ports, interrupts and their line, clock and alarm, the window, blocks switched off, a second channel. A case of `chip_display` has the pictures come from the thread |
| `chip_display` | sixty blanks in a second and fifty, the line, flips, a program that never flips, the overlay |
| `chip_bring_up` | nxdk's `pb_init` register by register and word by word, in 64 MiB: channel 0, the first context switch, memory objects rewritten from the pushbuffer, four frames in three buffers; with a `NullGpu`, and with a renderer that writes down, whose state must be the same in all four ways of running |
| `fifo` | methods, jumps, call and return, a ring that wraps, a patched jump, handles, the words that are errors and what ends each |
| `fifo_stops` | each stop and what ends it, and that nothing runs after the store that takes the access away |
| `front_end` | every method that has a name, unknown ones, uploads, shared rows, a program run once, fences and queries |
| `front_end_batch` | one quad in each form, all vertex formats, batches that are not as they should be |
| `front_end_2d` | blits, clip, blend, overlap, memory that was drawn into, rectangles, copies by line, the fence |
