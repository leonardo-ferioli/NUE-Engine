# Third-party code in the module of the Cell's SPUs (`src/legacy/cell_spu`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md): "decided" means that the licence was read and the piece is wanted, not that it is in the tree.

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| simde, fmt, toml++ | used where they are | `src/legacy/x360/third_party` | see [THIRD_PARTY_X360.md](THIRD_PARTY_X360.md) | MIT | simde: **yes** |
| Tables of `frest` and `frsqest`, exact references of single precision | decided | `include/nue_legacy/cell_spu/ops.h`, `tests/legacy/cell_spu` | [ps3recomp](https://github.com/sp00nznet/ps3recomp) `e85647a`, `runtime/spu/spu_helpers.h` | MIT | **yes** |
| Test vectors, and rows measured on a console for `cflts` and `cfltu` | decided | `tests/legacy/cell_spu/third_party/ps3recomp` | the same, `runtime/spu/tests/` | MIT | no (test) |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| RPCS3 `127867b` (`SPUOpcodes.h`, `SPUInterpreter.cpp`, `SPUCommonRecompiler.cpp`, `SPUThread.cpp`) | GPL-2.0 | opcodes, behaviour, how it finds and checks code in a local store |
| ps3autotests `b5cff06` (`tests/cpu/spu_*`) | GPL-2.0 | results of 190,000 instructions; read from a checkout by a test that is given its folder |
| GhidraSPU `b85076d`, LLVM 3.0 CellSPU | Apache-2.0, NCSA | formats and relocations, to check the table |
| IBM, Sony, Toshiba: SPU Instruction Set Architecture 1.2, SPU ABI 1.9, Cell Broadband Engine Architecture 1.02 | documents | the specification |

## For the owner

- **The estimate tables** are numbers of the hardware. RPCS3 (GPL) has the same ones, described as measured; ps3recomp (MIT) has them under the same names. They are
  taken from ps3recomp, with this note.
- **ps3recomp in general** states that several helpers follow RPCS3's interpreter. Whether any of them is a translation of GPL code was not examined. What comes from
  it is named above, piece by piece.
- Two of its files hold decryption keys (`tools/extract_jobmods.py`, `runtime/ppu/sdata_decrypt.h`, and `libs/filesystem/edat.c` of the console part): they stay out.
