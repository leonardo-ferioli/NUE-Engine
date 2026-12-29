# dol_loader: the files of GameCube and Wii

What a game of these consoles is made of: a program (DOL), code that it loads while it runs (REL), a disc with a table of files, and sometimes the map of its linker. The console's
tool turns them into the programs that the recompiler reads; the running game reads its disc and links its modules with the same code. The contract is in two headers:
`include/nue_legacy/dol/loader/executables.hpp` and `disc.hpp`.

| Folder | What it does |
|---|---|
| `executable/` | `dol`, `rel`: the headers and their checks; `relocations`: the lists of a REL, and what each type writes |
| `names/` | `map`: the maps of CodeWarrior's linker; `symbols`: a port's own list, or the `symbols.txt` of decomp-toolkit |
| `program/` | `make_dol`, `make_rel`: a `ppc::Program`; `small_data`: r2 and r13 out of the program's start; `seeds`: where functions begin |
| `disc/` | `header` (boot.bin), `fst` (the table of files), `contents` (the bytes of a disc out of memory and files), `folder`, `image`, `host_tree` (which file of the host is which entry), `host_file` |

```cpp
dol::Dol dol;
std::string error;
if (!dol::parse_dol(file, dol, &error)) return stop(error);                     // the text says what is wrong, and where
ppc::Program game = dol::make_program(file, dol, ppc::Cpu::Gekko, symbols, "game");
dol::add_references(game, rel_file, rel);                                       // for each module: functions of the game that only it calls
ppc::save(game, "game", &error);                                                // for nue_ppc_recomp

auto disc = dol::open_folder("data:disc", 0, &error);                           // 0 for a GameCube, 2 for a Wii
disc->read(offset, buffer);                                                     // from any thread, as the drive would
```

A console's own tool calls these; there is none here.

## The recompiler's program

* **DOL**: sections `.text0`, `.data0` and so on in the order of the file. The header has one range for `.bss`, `.sbss` and `.sbss2`, and initialised small data lies inside it; the
  program gets what is between the sections (`.bss0`, ...), so the order in which it is placed does not matter.
* **r2 and r13** come from the code: from the entry on, through calls, until both have an upper and a lower half. When that finds nothing, `_SDA2_BASE_` and `_SDA_BASE_` of a map are taken.
* **REL**: section n of the file is section n of the program. A relocation is a `Target`; a word with an address of code, or of the program, is a `CodePointer`. The place in another
  module, and a place outside the section it is counted from, is `kPpcLinked`: the generated code reads what the game's own linker has written.
* **Symbols** of a map or a list become functions where there is code. A module's addresses are offsets in a section. Which one, the map says by its order: its first section with
  functions is the first with code in the file. In a list, `(section + 1) << 24 | offset` names both, as the recompiler does.

## The disc

`open_folder` takes what a disc is extracted to: `sys/boot.bin`, `sys/bi2.bin`, `sys/main.dol`, `sys/apploader.img` (may be missing), `sys/fst.bin` and `files/`. On the Wii this is the
partition with the game. Everything keeps the offset it has on the disc.

* A file that has become smaller, or larger, has its new size in the table; a larger one lies behind the end of the others. The same goes for `main.dol`. The table and `boot.bin` that the
  game gets say so.
* A file that is in the table and not in the folder is named in the log, and reading it fails.
* A file that is not in the table is counted in the log. Without `sys/fst.bin` a table is made with everything there is.
* Names are compared without case, as the console does. A name with bytes that are not ASCII, or that Windows does not allow, was changed by the tool that extracted it: the file that
  is left in its folder and has its size is taken, when there is only one.

`open_image` reads a plain image of a GameCube's disc, also one that is cut behind its last file.

`find_entry` follows the console's `DVDConvertPathToEntrynum`, with the root as the current directory. Two things of it are easily missed: a second separator leads back to the root,
and a name with a separator behind it is only looked for among directories.

## Refused, with a text

* A DOL whose sections lie over each other, or that starts where it has no code. A REL that is linked already, has two `.bss`, another size of it than its header, a prolog outside its
  code, a relocation of an unknown type, in `.bss`, or outside its section. The console's linker looks at none of this.
* `relocate` writes nothing for a branch that does not reach; the console writes the bits that fit, and the game jumps somewhere. Whoever links decides what to say.
* Images that are compressed (CISO, GCZ, WIA, RVZ, WBFS), a game inside another disc (TGC), and any Wii image, which is encrypted: the text names the format. Extract them first.

## Accepted, without effect

* A second list of relocations against the same module: the console's linker takes the first.
* The closure tree and the memory map of a linker's map, its lines for what was left out, and the alignment in it. Lines that are not understood are counted (`MapReport`).
* The apploader is only bytes at its place: nothing runs it.

## Missing

* Maps of other linkers (GNU ld, ProDG).
* RSO modules, which only some Wii games have: `wii/loader` reads them.
* Names of files are given as the bytes of the disc (Shift-JIS on Japanese ones). Nothing converts them; in a table that is made here they are the host's UTF-8.
* Two entries of a table over the same bytes: the first one's file is read for both. Only when a mod changes one of them does it matter.
* Nothing here has seen the files of a real game yet.

## Tests

`tests/legacy/dol/loader`, with files that the tests write themselves, byte by byte:

| Test | What it checks |
|---|---|
| `dol` | the fields; fifteen kinds of damage and every shorter length; `.bss` around the small data; r2 and r13 out of several ways to write the start; the program saved and loaded |
| `rel` | the three versions of the header, 32 kinds of damage, one relocation of each type at its place, long distances, a second list |
| `link` | the word that each type writes, branches at the limit of their reach and behind it, a module at two addresses against expected words, the program of a module, sections of symbols |
| `map`, `symbols` | the three forms of maps, lines cut anywhere, both forms of lists, wrong lines with their numbers |
| `fst` | a table typed as bytes, written again, offsets above 4 GB, 28 paths, damage |
| `disc` | GameCube and Wii: a folder read in steps of four sizes against the image it came from, four threads over forty files, a mod's changes, names that no host has, a made table, errors |
| `image` | a cut image, and sixteen that are refused |
| `damage` | 30,000 files with random changes: what is taken is whole in itself |
| `linked` | a DOL and a REL through the loader and the recompiler, then the module read from its file, linked at two places, called and calling |

All of them, and `contract`, pass in CI (`legacy-ppc`) on Linux x64, Windows x64 and Linux ARM64, and on Linux x64 with this module alone. For Android ARM64 the module is compiled
there, without tests.
