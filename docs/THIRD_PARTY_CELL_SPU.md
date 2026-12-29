# Third-party code in the module of the Cell's SPUs (`src/legacy/cell_spu`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md): "decided" means that the licence was read and the piece is wanted, not that it is in the tree.

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| simde, fmt, toml++ | used where they are | `src/legacy/x360/third_party` | see [THIRD_PARTY_X360.md](THIRD_PARTY_X360.md) | MIT | simde: **yes** |
| xxHash 0.8.3 (`2bf8313`), one header | used where it is | `src/legacy/x360/third_party/xxhash` | see [THIRD_PARTY_X360.md](THIRD_PARTY_X360.md) | BSD-2-Clause (`src/legacy/x360/licenses/xxHash-BSD-2-Clause.txt`) | **yes**: `code_hash()` is in the run-time library |
| Tables of `frest` and `frsqest`; the rule of `cflts` and `cfltu` for zeros and large scales | yes (numbers and rules; the code is another) | `include/nue_legacy/cell_spu/ops/{estimate,float_exact}.h` | [ps3recomp](https://github.com/sp00nznet/ps3recomp) `e85647a`, `runtime/spu/spu_helpers.h` | MIT (`src/legacy/cell_spu/third_party/ps3recomp/LICENSE`) | **yes** |
| Rows measured on a console for `cflts` and `cfltu` | yes, as they are | `tests/legacy/cell_spu/third_party/ps3recomp` | the same, `runtime/spu/tests/spu_cfl_console_lanes.inc` | MIT (`LICENSE` there) | no (test) |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| RPCS3 `127867b` (`SPUOpcodes.h`, `SPUInterpreter.cpp`, `SPUCommonRecompiler.cpp`, `SPUThread.cpp`) | GPL-2.0 | opcodes, behaviour, how it finds and checks code in a local store |
| RPCS3, `sys_spu.h`, `sys_spu.cpp` | GPL-2.0 | which program headers of a program file the console's kernel takes, and what it makes of them |
| ps3autotests `b5cff06` (`tests/cpu/spu_*`) | GPL-2.0 | results of 352,000 instructions on a console; read from a checkout by a test that is given its folder (`NUE_PS3AUTOTESTS`). In the tree are 156 digests over such results, and the operands they belong to |
| GhidraSPU `b85076d`, LLVM 3.0 CellSPU | Apache-2.0, NCSA | formats and relocations, to check the table |
| IBM, Sony, Toshiba: SPU Instruction Set Architecture 1.2, SPU ABI 1.9, Cell Broadband Engine Architecture 1.02 | documents | the specification |

## For the owner

- **The estimate tables** are numbers of the hardware. RPCS3 (GPL) has the same ones, described as measured; ps3recomp (MIT) has them under the same names. They are
  taken from ps3recomp, with this note.
- **Digests of ps3autotests' results** (`tests/legacy/cell_spu/test_ops_recorded.cpp`): one number of 64 bits for each instruction, over results that a model of NUE's own computed and that
  agree with the recorded files. No line of the files is in the tree, but the lists of operands in `reference_recorded.hpp` (0, 1, 2, 3, 4, -1, 1.5, 1.6 ...) are those of its programs: without
  the same ones the digests say nothing. If that is too near to GPL test data, these two files go and nothing else changes.
- **ps3recomp in general** states that several helpers follow RPCS3's interpreter. Whether any of them is a translation of GPL code was not examined. What comes from
  it is named above, piece by piece.
- Two of its files hold decryption keys (`tools/extract_jobmods.py`, `runtime/ppu/sdata_decrypt.h`, and `libs/filesystem/edat.c` of the console part): they stay out.
