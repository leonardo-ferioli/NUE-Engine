# Third-party code in the PowerPC family (`src/legacy/ppc`)

One register per console and one per shared module. This one covers the recompiler and the run time of the family; the others are
[THIRD_PARTY_CELL_SPU.md](THIRD_PARTY_CELL_SPU.md), [THIRD_PARTY_ATRAC.md](THIRD_PARTY_ATRAC.md), [THIRD_PARTY_DOL.md](THIRD_PARTY_DOL.md) (what GameCube and Wii share), [THIRD_PARTY_PS3.md](THIRD_PARTY_PS3.md),
[THIRD_PARTY_WIIU.md](THIRD_PARTY_WIIU.md), [THIRD_PARTY_WII.md](THIRD_PARTY_WII.md) and [THIRD_PARTY_GAMECUBE.md](THIRD_PARTY_GAMECUBE.md).

**In the tree** says "yes" when the files are there. "decided" means that the licence was read and the piece is wanted: whoever brings it adds the files, their
licence text, and changes the row. Code from outside lies in a `third_party/` folder of the module that uses it, apart from NUE's own.

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| Instruction table | yes | `third_party/powerpc-rs/isa.yaml`; `isa/ops.inc` is generated from it | [powerpc-rs](https://github.com/encounter/powerpc-rs) `4643ee0` | MIT or Apache-2.0 (MIT taken) | no (tool) |
| Register types, memory macros, names of the generated code | yes, rewritten around them | `include/nue_legacy/ppc/{types,memory,code}.h` | `src/legacy/x360` of NUE at `d97e5eb`, from [ReXenon](https://github.com/zer0ducksgiven/ReXenon) `c8f1b3e` and [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) | MIT (`licenses/ReXenon-XenonRecomp-MIT.md`) | **yes** |
| Instruction printers: integer, compare, rotate, load and store, system | yes, rewritten for both modes of the processor | `recomp/{integer,compare,rotate,load_store,string,system}.cpp` | the same: `src/legacy/x360/recomp/recompiler.cpp` | MIT | no (tool) |
| Vector instructions of the Cell: what each becomes, unaligned accesses in pairs | yes, written anew after them | `recomp/vector_*.cpp`, `include/nue_legacy/ppc/altivec.h`, `include/nue_legacy/ppc/altivec/` | the same: `recomp/{recompiler,unaligned_vectors}.cpp` and `ppc_context.h` of `src/legacy/x360` | MIT | the headers: **yes** |
| Vector estimates of the Cell: the lines of `vlogefp` and `vexptefp`, the rounding of all four; recorded results | yes (numbers and rules; the code is another) | `include/nue_legacy/ppc/altivec/estimates.h`; `tests/legacy/ppc/altivec/recorded_estimates.hpp` | [rexglue-sdk](https://github.com/rexglue/rexglue-sdk) `62ca06c`, `include/rex/ppc/fpu.h`, `tests/unit/ppc/estimate{,_nj0}_cases.h` | BSD-3-Clause (`licenses/rexglue-sdk-BSD-3-Clause.md`) | the header: **yes** |
| Expected results of Andrew Church's test of the Cell: vector instructions | yes (operands and results, written down by a script) | `tests/legacy/ppc/altivec/cell_results.hpp` | https://achurch.org/cpu-tests/cell-ppu.s, read on 2026-12-26 | "No copyright is claimed on this file" | no (test) |
| Register passes | yes, written anew after their design | `passes/` | the same: `src/legacy/x360/recomp/{volatile_locals,nonvolatile_context,whole_registers}.cpp` | MIT | no (tool) |
| simde, fmt, toml++ | used where they are | `src/legacy/x360/third_party/{simde,fmt,tomlplusplus}` | see [THIRD_PARTY_X360.md](THIRD_PARTY_X360.md) | MIT | simde: **yes** |
| Instruction printers: scalar floating point; `ppc_frsqrte` of the Cell | yes, rewritten for both kinds of processor | `recomp/{float,float_convert}.cpp`, `include/nue_legacy/ppc/float.h` | the same: `recomp/recompiler.cpp` and `ppc_context.h` of `src/legacy/x360` | MIT | the header: **yes** |
| Estimate tables of the 750 family | yes (numbers) | `include/nue_legacy/ppc/float.h` | `runtime/include/cafe/ppc_ops.h` of the [Tekken Tag Tournament 2 port](https://github.com/Petexy/Tekken-Tag-2-Recompiled) `19ace6c` | MIT (`licenses/Tekken-Tag-2-Recompiled-MIT.md`) | **yes** |
| Rules of the quantised loads and stores | yes (rules; written anew on vectors, with another rule for NaNs) | `include/nue_legacy/ppc/paired.h` | the same file | MIT | **yes** |
| Table of the Cell's `fres`; recorded results of `fres` and `frsqrte` | yes (numbers) | `include/nue_legacy/ppc/float.h`; `tests/legacy/ppc/float/known.cpp` | [rexglue-sdk](https://github.com/rexglue/rexglue-sdk) `62ca06c`, `include/rex/ppc/fpu.h`, `tests/unit/ppc/estimate_cases.h` | BSD-3-Clause (`licenses/rexglue-sdk-BSD-3-Clause.md`) | the header: **yes** |
| Expected results of Andrew Church's processor tests: estimates of the 750 family, edge cases of arithmetic, FPSCR | yes (numbers and steps, retyped as C++) | `tests/legacy/ppc/float/{church.hpp,known.cpp,status.cpp}` | https://achurch.org/cpu-tests/ppc750cl.s, `cell-ppu.s` | "No copyright is claimed on this file" | no (test) |
| Expected results of the same tests: paired singles, quantised loads and stores | yes (numbers, retyped as C++) | `tests/legacy/ppc/{paired,quantized}/known.cpp` | https://achurch.org/cpu-tests/ppc750cl.s, read on 2026-12-26 | "No copyright is claimed on this file" | no (test) |
| Finding functions, jump tables and save helpers: the values an abstract machine keeps, prologues, the helpers' first words | yes, written anew in C++ after its design | `analyse/` | [decomp-toolkit](https://github.com/encounter/decomp-toolkit) `3eb7314`, `src/analysis/{vm,slices,cfa,pass}.rs` | MIT or Apache-2.0 (MIT taken: `analyse/LICENSE-decomp-toolkit.md`) | no (tool) |
| Interpreter of the Gekko, as the reference of a test | yes, as it is: `gekkoc.{cpp,h}`, `gekkodec.{cpp,h}`, `gqr.h` | `tests/legacy/ppc/third_party/pureikyubu`; what it needs around it is NUE's: `tests/legacy/ppc/conformance/gekko/stub` | [pureikyubu](https://github.com/emu-russia/pureikyubu) `69572aa`, `src/` | CC0-1.0 (`LICENSE` there) | no (test) |
| Andrew Church's processor tests `ppc750cl.s`, `cell-ppu.s` | yes, as they are | `tests/legacy/ppc/achurch` | https://achurch.org/cpu-tests/, read on 2026-12-26 | "No copyright is claimed on this file" | no (test) |
| Known answers for the Cell: the rules of the integer and floating-point instructions, and the operands they are tried with | yes, written over from Python to C++ | `tests/legacy/ppc/third_party/ps3recomp/rules.hpp` | [ps3recomp](https://github.com/sp00nznet/ps3recomp) `e85647a`, `tests/guest/gen_vectors.py` | MIT (`LICENSE` there) | no (test) |
| Numbers, names and operands of SPIR-V's instructions, for the evaluator and the disassembler of the SPIR-V kit | yes, as tables that a script writes | `src/legacy/spirv_kit/isa/{opcodes,names}.inc`, made by `isa/gen_opcodes.py` | [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) `ce4f29c`, `spirv.core.grammar.json`, `extinst.glsl.std.450.grammar.json` | the Khronos licence of the MIT kind (`src/legacy/spirv_kit/LICENSE-SPIRV-Headers.md`) | no, unless a game links the evaluator |

The GPL disassembler of `src/legacy/x360/disasm` is **not** used here: the family's tools carry no GPL code.

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| Dolphin `fdecfb0`, RPCS3 `127867b`, decaf-emu `e6c528a` | GPL | behaviour of instructions; RPCS3's analysis of PPU programs |
| Cemu `c9f3f1b`, ZeldaWWHDRecomp `0ba6a4b` | MPL-2.0 | Espresso: exact single loads and stores, passes, threads and cores |
| DolRecomp `02e27ac` | GPL-3.0 | the other shape of a GameCube recompiler (functions entered at any instruction) |
| ps3recomp `e85647a` (`runtime/ppu/ppu_vmx.h`) | MIT | the 24 AltiVec instructions that the Xbox 360 does not have |
| ps3recomp `e85647a` (`tools/ppu_lifter.py`), Smash4PC `f145e7f` and the Tekken port `19ace6c` (`recomp/src/program.cpp`) | MIT | which shapes of jump tables PlayStation 3 programs have; that a function may be divided anywhere; tables of `b` in Wii U programs |
| lld (`ELF/Arch/PPC64.cpp`), Linux (`arch/powerpc/lib/crtsavres.S`) | Apache-2.0 with LLVM exception; GPL-2.0 or later | the order of the instructions in the 64-bit helpers that save and restore registers |
| decaf-emu's results recorded on a console (`tests/cpu/data`) | GPL-3.0 | read from a checkout by a test that is given its folder, as Xenia's tests are; not in the tree |

## For the owner

- **CC0-1.0** (pureikyubu) is not in the list of licences of the order, though it asks for less than any of them. Treated as one that may be brought in.
- **Signatures of SDK functions** (decomp-toolkit `assets/signatures`, MIT or Apache-2.0): each is the masked machine code of a function of the console's SDK. They are
  not brought in. A port names the functions it needs, from its game's linker map or a list of its own.
- **NWiiRecomp** (`595f176`): its licence forbids commercial use and use for machine learning. Only its README and headers were read, for how it is organised. Nothing
  comes from it.
