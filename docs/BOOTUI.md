# The windows of the first run (`nue_bootui`)

Before a game's own first frame the runtime has things to say: where the user's game files go, how far the one-time
preparation of those files is, what went wrong. `nue_bootui` draws that, with the same code on every system and with the
look of the figures of the README.

The module only shows what it is given. It reads no files, starts no work, takes no input and has no buttons.

* Public header: `include/nue_bootui/bootui.h` (C). Library: `nue_bootui` (static, alias `nue::bootui`), on top of `nue::nue`.
* Source: `src/bootui/`. Tests: `tests/bootui/`. Sample: `src/bootui/sample/` (`nue_sample_bootui`).

## One window, three kinds

Every kind is the same box, so nothing moves when the kind changes:

```
+--[ game ]---------------------------[ ERR code ]--+     the strip: the game's name; an error shows its code at the right
|  TITLE IN DOTS                                    |     the title
|  place A                                          |     LOADING: the bar and the percentage; MESSAGE, ERROR: a line with a square in front
|  place B                                          |     LOADING: what it is doing; ERROR: what to do
+---------------------------------------------------+
```

| Kind | Title | Place A | Place B |
|---|---|---|---|
| `NUE_BOOTUI_MESSAGE` | what to do, such as `DROP YOUR GAME FILES` | one line with an amber square, such as the folder | - |
| `NUE_BOOTUI_LOADING` | the step, such as `RECOMPILING TEXTURES` | the bar in cells and the percentage | what it is doing, and the file at the right |
| `NUE_BOOTUI_ERROR` | the code name of the error | what happened, with a red square | what to do |

Above the window, on every frame: the wordmark, `RECOMP`, and at the right whatever the caller gives as the device
(system, graphics chip, renderer).

## The look is the README's

The palette, the 5x7 dot matrix and the wordmark in scan lines are not drawn again for the runtime: they are read from the
generator of the README figures.

```
python tools/readme_assets/gen_bootui_tables.py            writes src/bootui/bootui_tables.inc
python tools/readme_assets/gen_bootui_tables.py --check    what the test nue_bootui_tables_current runs
```

A change of a letter or of a colour in `tools/readme_assets/gen_assets.py` reaches the runtime by running the script again.
The script adds the signs the figures never needed (`% : ; < = > ? ! ( )` and others) in the same matrix.

Two things differ from the figures, because a runtime has no system fonts: the small text is the same dot matrix with one
unit per cell (the figures use the reader's monospace face), and everything is in capitals. Text is ASCII; a letter the
matrix does not have is drawn as a small box.

What moves, all of it a function of the clock and of the moment the title last changed:

* the title has a ghost a little to its right (amber; red in an error) that breathes;
* a new title settles from noise letter by letter, and for a third of a second some of its rows tear sideways;
* the cell at the front of the bar lights up as the work goes on, and a crest of light runs along the lit cells;
* the square of place A pulses; an error writes its two lines out and ends with a cursor;
* an amber band runs down the wordmark, as in the hero figure.

## Sizes

The layout is in units. A unit is a whole number of device pixels, so every dot stays square.

| Frame | Units | Window |
|---|---|---|
| wider than tall | as many pixels per unit as keep the window within 62 % of the width (1 at 1280x720, 2 at 1920x1080 and 2560x1440, 4 at 3840x2160) | 560 units wide |
| taller than wide, or less than 640 units wide | as many as keep it within 92 % of the width (3 at 1080x2400) | up to 328 units wide; the device goes under the wordmark |

Titles and lines wrap on words and the window grows downwards; a word longer than a line is cut. `nue_bootui_desc.scale`
sets the pixels per unit by hand.

## The general errors

`nue_bootui_error_window` fills a window for one of them. The codes are four letters and digits that read as the word.

| Code | Code name | When | What to do (place B) |
|---|---|---|---|
| `M1S5` | MISSING SECTORS | files of the game are not in the folder | RELOAD FULL GAME FOLDER // RELAUNCH |
| `C0RR` | CORRUPT BLOCK | a file is not the one expected | RECOPY FILE FROM SOURCE // RELAUNCH |
| `D15K` | DISK SATURATED | not enough free space | PURGE SPACE // RELAUNCH |
| `D3NY` | ACCESS DENIED | the place of the installed game could not be written | GRANT ACCESS // RELAUNCH |
| `GPU0` | GPU REJECTED | the graphics chip lacks what the game needs | UPDATE DRIVER // RELAUNCH |
| `H4LT` | PROCESS HALTED | the preparation stopped half way; it goes on where it stopped | RELAUNCH TO RESUME |
| `F4LT` | UNKNOWN FAULT | anything else | DUMP IN NUE LAUNCHER \ LOGS |

## Using it

```c
nue_bootui_desc d = { sizeof d };
d.device = "WINDOWS ARM64 \xc2\xb7 ADRENO X1-85 \xc2\xb7 VULKAN 1.3";
d.view = 0;
nue_bootui ui;
nue_bootui_create(&d, &ui);

/* every frame, on the render thread */
nue_bootui_window w = { sizeof w };
w.kind = NUE_BOOTUI_LOADING;
w.game = "NEED FOR SPEED UNDERGROUND 2";
w.title = "RECOMPILING TEXTURES";
w.progress = 0.37f;
w.line_b = "TEXTURE 2,264 OF 6,119";
w.line_b_end = "CARS/SKYLINE/TEXTURES.BIN";
nue_bootui_draw(ui, gfx, &w);
nue_gfx_present(gfx, NULL);

nue_bootui_destroy(ui);            /* before nue_gfx_destroy */
```

Two layers:

* `nue_bootui_build` gives the frame as coloured rectangles in device pixels. It needs no graphics module; the tests read it,
  and a port with a renderer of its own can draw the rectangles itself.
* `nue_bootui_draw` submits those rectangles through bgfx into one view (`-DNUE_WITH_GFX=ON`). It uses bgfx's own
  pre-compiled shader pair, the one `samples/hello_gfx` uses, so nothing is compiled when the engine is built. In a build
  without the graphics module it answers `NUE_ERR_UNSUPPORTED`.

## State

Checked by CI at commit 323d5203 (run 52437878991, 2026-12-29):

| What | Where | Result |
|---|---|---|
| The layout: `nue_bootui_test_layout`, 10 cases | Windows x64, Windows x86, Linux x64 | passed |
| The tables are what the script writes: `nue_bootui_tables_current` | the same three | passed |
| The whole loop of the sample through bgfx's Noop renderer: `nue_bootui_smoke` | Windows x64 with `NUE_WITH_GFX` | passed |
| Compiled with the bgfx drawing, not run | Android arm64 | built |
| Compiled without the bgfx drawing, not run | iOS arm64 | built |
| Compiled with the bgfx drawing | iOS arm64 (job `ios-arm64-gfx`) | no result: the job was cancelled, as in the runs of the other branches that day |

**Not verified:** no graphics card has drawn these windows through bgfx. The Noop renderer runs the code and draws nothing. On
Windows the layout has been looked at in a viewer that paints its rectangles itself, without bgfx.

## Not done

* The header is in its own folder and is not in the ABI guard of `include/nue` yet.
* The library is not installed with the SDK (`cmake --install`).
* Letters outside ASCII: the matrix has none. The README's other four languages need them.
* Nothing connects the window to the storage or to the preparation of a game's files: a caller fills the window.
