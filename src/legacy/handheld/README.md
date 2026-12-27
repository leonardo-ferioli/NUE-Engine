# legacy_handheld: packed data and arithmetic that several handhelds share

`nue::legacy_handheld`, option `NUE_WITH_LEGACY_HANDHELD` (off). It knows no memory, no register and no time of a console: whoever calls it has them.

| Header | What | Used by |
|---|---|---|
| `handheld/compression.hpp`, `Stream` and `unpack_*` | LZ, Huffman (4 and 8 bits), run length, differences, bit widening, as the BIOSes unpack them | `gba/system`, `nds/system` |
| `handheld/compression.hpp`, `unpack_backward` | the backward LZ of programs | `nds/loader`, `n3ds/loader` |
| `handheld/arithmetic.hpp` | division with the BIOS's three results, square root | `gba/system`, `nds/system` |

A `Stream` is one unpacking: `read()` gives the next packed byte (or asks a callback of the title), `write()` takes the next unpacked one, `written(n)` gives back what the
memory has. So the variants for video memory, which write halfwords, and the ones with callbacks differ in their `Stream` and not in the format.

**Where it differs from the console.** Damaged data end: no more than the announced number of bytes is written, and the function says `false`; the console hangs or writes on.
`unpack_bits` writes whole words, as the console does: a rest of less than 32 bits is lost.

**Tests** (`tests/legacy/handheld`, no game needed): each format with data written by hand, what a small packer in the test made, copies that overlap themselves, damaged data;
the backward format with a known vector and with programs that the test packs; division and root at their ends.
