# PlayStation: loader

From a disc to the program that it starts with: `SYSTEM.CNF`, the executable (PS-X EXE), and the description that `nue_mips_recomp` reads. The tool `nue_ps1_program` does all of it from the command line, overlays
included.

Module `nue_legacy_ps1_loader`, option `NUE_WITH_LEGACY_PS1_LOADER`, tests `nue_test_legacy_ps1_loader_*`. It needs `nue_legacy_mips` (the program description) and `nue_legacy_disc`. What the console's modules agree on is
in `include/nue_legacy/ps1/ps1.hpp`; the family is described in [src/legacy/mips/README.md](../../mips/README.md).

```cpp
disc::FileSystem files;                                            // nue_legacy_disc, mounted on the game's disc
ps1::BootFile boot;
ps1::Exe exe;
std::string error;
if (!ps1::read_boot_file(files, &boot, &error) || !ps1::parse_exe(boot.bytes, &exe, &error)) return fail(error);
ps1::place_exe(exe, machine->base());                              // the image, and the zeros that the header asks for
machine->add_code(my_game_module);                                 // what nue_mips_recomp wrote about the same bytes
```

The kernel (`ps1/system`) sets `$gp` and `$sp` and calls `exe.pc` with the arguments 1 and 0, as the console's does.

## The tool

```
nue_ps1_program <disc or exe> [--overlay name=FILE,offset,size,address,key ...] <out.nmp>
```

`<disc>` is anything that `nue_legacy_disc` opens. Each `--overlay` is a piece of a file that the game loads later to `address`; it becomes a program of its own, `<name>.nmp` beside `<out.nmp>`, with one section that has
`key`. `FILE` is looked for on the disc, then on this machine: a project that unpacks a game's archives names the result. `size` 0 goes to the end of the file. Numbers are decimal or `0x...`. The exit code is 0, 1 with a
line that says what is wrong, or 2 for a wrong command line. A `.nmp` file holds the game's code: it stays with the project that made it, and never goes into NUE.

## What it does

| | |
|---|---|
| PS-X EXE | entry point, `$gp`, address and size of the image, the range to clear, the stack. Refused with a reason: another magic, a file that is shorter than its header or its image, an image or a range outside the 2 MiB, an address that is not a multiple of 4, an entry point outside the image |
| `SYSTEM.CNF` | `BOOT` with its argument, `TCB`, `EVENT`, `STACK`; spaces and tabs around the `=` or none; lines that end with CR, LF or both; what is missing keeps the kernel's default |
| the boot file | the one that `SYSTEM.CNF` names, or `PSX.EXE` on a disc without it |
| overlays | a piece of a file, for an address of the console's memory |

The section of a program has the bytes that are in memory after `place_exe`, zeros of the cleared range included, because the bridge recognises code by the hash of its bytes.

## What it takes and does nothing with

- The second section of the header (0x20, 0x24), which no kernel loads, and the text about the region at 0x4C, which nobody checks.
- Other lines of `SYSTEM.CNF` (`VMODE` and the like).

## What is missing

- PS-X EXR, the form that can be loaded anywhere, which only programs of the development kit load. It is refused by name.
- `.cpe` and `.psf` files, and executables that are packed: of these the recompiler sees the unpacker. A project dumps the memory after it has run, and gives that as an overlay.
- Finding overlays. The console has no table of them: which files a game loads, and where to, is found out for each game.

## Where it differs from the console

- A damaged header is refused with a message. The console loads what it can, and hangs.
- A path in `BOOT` of more than 127 characters counts as missing, and is not cut off.

## Tests, and where their truth comes from

Every executable and every disc is made by the test; no file of a game was read.

| Test | |
|---|---|
| `exe` | the header's fields at the offsets of the format's description; one damaged field at a time, with the message; memory after loading, byte by byte over the whole 2 MiB; the program description against that memory |
| `system_cnf` | the forms of the file, with results worked out by hand from the description of the kernel's rules; paths |
| `disc` | discs written with `disc::ImageBuilder`: with `SYSTEM.CNF`, without it, and with one that names a file that is not there |
| `overlay` | the text of `--overlay`, right and wrong; the pieces of a file |
| `tool` | runs `nue_ps1_program` on an image, on an executable and on wrong input, and loads the `.nmp` files again |

## Origin

Everything here was written for NUE. The layout of the header and the rules of `SYSTEM.CNF` were read in the psx-spx notes (`psx-spx/psx-spx.github.io`, commit `6d7d1bc106a7e0b616b0330fe58401ab1ba57f0f`). They have no
licence: facts were taken from them, no text and no tables. How a kernel reads the two files was compared with OpenBIOS (`pcsx-redux/nugget`, commit
`2b06a86e4fb5f2ef3b55effd44c76827576ab759`, MIT). No code was brought from outside.
