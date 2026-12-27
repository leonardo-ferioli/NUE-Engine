# Interpreter of the Gekko, from pureikyubu

`gekkoc.cpp`, `gekkoc.h` (the interpreter), `gekkodec.cpp`, `gekkodec.h` (its decoder) and `gqr.h` (quantised values) of
[pureikyubu](https://github.com/emu-russia/pureikyubu) at `69572aa22ca44646807b9973dc830592c5d266e8`, folder `src/`. CC0 1.0 Universal (`LICENSE`).

The files are as they are there, apart from the line ends (LF here). What they ask of the emulator around them, `pch.h`, is NUE's own and lies with the test that uses
them: `tests/legacy/ppc/conformance/gekko/stub/pch.h`. Only that test compiles them; no module and no tool contains them.
