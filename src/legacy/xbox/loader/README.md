# legacy_xbox_loader: executables and discs of the Xbox

Reads an XBE, prepares it for the recompiler, and puts it in the memory of the running console. Reads disc images, finds the executables on them, and makes one a root of
NUE's virtual file system, so that a title runs from its image. Option `NUE_WITH_LEGACY_XBOX_LOADER`, target `nue::legacy_xbox_loader`, tool `nue_xbox_unpack`. Needs
`legacy_x86` (the program folder) and `nue::nue` (files).

| Header in `include/nue_legacy/xbox/loader/` | File | |
|---|---|---|
| `xbe.hpp` | `parse.cpp`, `reader.*` | header, certificate, sections, SDK libraries, import table; the four pairs of constants that hide the entry point; `to_program` |
| | `tls.cpp` | the directory of thread-local storage, checked, with its callbacks |
| | `extras.cpp` | features of the libraries, names of the program it was built from, inserted files (`$$XTIMAGE`, `$$XSIMAGE`) |
| | `image.cpp` | the image in memory as the kernel puts it: headers, preloaded sections, import table; `load_section` and `unload_section` with their counts |
| `xdvdfs.hpp` | `xdvdfs.cpp`, `xdvdfs_table.*`, `disc_file.cpp`, `code_page.*` | the disc's file system: `Disc::open` over a function that reads bytes, `Disc::open_file` over a file |
| `disc_provider.hpp` | `disc_provider.cpp` | `mount_image("disc", "game.iso")`: from then on `disc:` is the disc |
| `disc_programs.hpp` | `disc_programs.cpp` | the executables on a disc, and a name for the recompiled code of each |
| `kernel_exports.hpp` | `tools/gen_exports.py` | the kernel's exports; the script writes `kernel_exports.inc` from nxdk's list |

## The tool

    nue_xbox_unpack <default.xbe> <folder> [name]        the program folder that nue_x86_recomp reads, named "game" when no name is given
    nue_xbox_unpack <image> <folder> [name]              the same from a disc
    nue_xbox_unpack <image> <folder> [name] --only <path on the disc>
    nue_xbox_unpack --list <image>
    nue_xbox_unpack --extract <image> <folder>

An image is a dump of the whole disc or of the title's partition; the tool sees which. With one executable on the disc (or `--only`) its program goes to `<folder>`. With
several, a launcher and the game for instance, each goes to a folder of its own below it, named after its file: `default.xbe` to `<folder>/default`, `media/game.xbe` to
`<folder>/game`, and `<name>_default`, `<name>_game` when a name is given. The name is also what the generated functions begin with, so all of them can be in one port. One
that is damaged is reported and the exit code is 1; the others are written all the same.

## The disc in the running game

    std::string error;
    if (NUE_FAILED(loader::mount_image("disc", "data:game.iso", &error))) ...
    system::SystemConfig config;
    config.disc = "disc:";

The directories are read once, when the image is opened. Reads go straight to the image without a lock, from any number of threads. A folder mounted later in the same root
lies over the disc (mods). An image in several pieces, or in an archive of the port: `Disc::open` with a function of its own, then `mount_disc`.

## Coverage

Implemented:
- Retail, debug, beta and Chihiro executables with the three sizes of header; sections on demand, also those that share pages with a neighbour that comes or goes.
- XDVDFS from a dump of the whole disc (partition at `0x18300000`) or of the partition; names in the console's code page, given and found in UTF-8.

Accepted and ignored: the signature, the digests of sections, the logo, the debugger's import table, attributes of files other than "directory".

Missing: images that are compressed (CSO, CCI) or in several files; a host opens them with a reader of its own. The hard disk's format (FATX): a port keeps those files in
folders. Discs of the Xbox 360 are recognised and refused: `legacy_x360` has its own loader.

## Differences from the console

- Signatures are not checked. No key is here or needed.
- A section keeps its bytes after it was unloaded: the console takes its pages away, and a known title reads them all the same. When a page comes back for another section it
  is zero, as there.
- A TLS directory that names something outside the image, or in a section that is not loaded at the start, is an error of the loader. On the console the title's own start
  code would write there or stop.
- A name on the disc is found wherever its directory has it. The console walks the tree and misses an entry that stands in the wrong place.
- A damaged disc is refused as a whole, when it is opened, with the name of the place. The console finds out at the file.

## Tests

They run in CI (`legacy-x86`: Linux and Windows on x86-64, Linux on arm64), with executables and discs that the tests write (`tests/legacy/xbox/xbe_builder.hpp`,
`tests/legacy/xbox/loader/disc_builder.hpp`). No dump of a real disc and no executable of a title was read.

| Test | Checks |
|---|---|
| `xbe` | reading, the four pairs of constants, the image in memory, the exports |
| `xbe_extras` | the TLS directory and its lies, features with the three sizes of header, debug names, pictures |
| `xbe_sections` | neighbours in one page that come, go and come back; new pages are zero; the counters |
| `xbe_damaged` | a file cut at any place, 6000 files with up to three faults: no byte is written outside the image |
| `xdvdfs` | trees with both sides, tables of several sectors with their filling, reads over sectors and ends, a whole dump, empty directories, letters, six threads |
| `xdvdfs_damaged` | circles, offsets, names, cut images, each with its text; every byte of the tables with eight values: nothing outside the image is read |
| `disc_provider` | a title read through `nue_file_*` and `nue_vfs_*`, streaming from eight threads, asynchronous reads, how long a disc lives, folders over and under it |
| `disc_programs` | which files are executables, their names |
| `unpack` | the tool itself: one and several executables, `--only`, `--list`, `--extract`, its errors; then the same image as `disc:` and the hash the bridge compares |
