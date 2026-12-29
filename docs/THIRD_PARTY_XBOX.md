# Third-party code in the Xbox modules (`src/legacy/xbox`)

The processor's part is in [THIRD_PARTY_X86.md](THIRD_PARTY_X86.md).

## Copied into the tree

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| List of the kernel's exports | `loader/third_party/nxdk/xboxkrnl.exe.def`; `include/nue_legacy/xbox/loader/kernel_exports.inc` is written from it | [nxdk](https://github.com/XboxDev/nxdk) `112f0f4a52076a6db1f8f67c6ca7b118cc9341e9`, untouched | CC0-1.0 | yes (the table) |
| Vertex program decoder and interpreter | `gfx/third_party/nv2a_vsh_cpu` | [nv2a_vsh_cpu](https://github.com/xemu-project/nv2a_vsh_cpu) `1115255708c10c4841b65dcd2223262e7a316598`, untouched | Unlicense; the disassembler has Mesa's MIT notice in the file (Brian Paul, VMware) | yes |
| Register combiners in C | `tests/legacy/xbox/gfx/third_party/xboxrecomp_combiner` | [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) `e71693bb389e604cefd2f39dc35cc18b1a8ff5c2`, `src/kernel/nv2a_combiner.{c,h}`, untouched | MIT | no: a test compares with it |

The commit "x86: the outside code its modules start from, untouched" is the untouched copy.

## Written from the files of others

| What | From | Licence |
|---|---|---|
| structures in `include/nue_legacy/xbox/kernel_types.hpp` | nxdk `lib/xboxkrnl/xboxkrnl.h` | CC0-1.0 |
| the kernel's records in `system/{ex,hal,xe}`: settings and their numbers, read-write lock, shutdown registration, launch data page, hardware and kernel version | nxdk `lib/xboxkrnl/xboxkrnl.h`, same commit | CC0-1.0 |
| sizes and rates of the display's timings in `system/av/modes.cpp`, from the list of modes; no code | nxdk `lib/hal/video.c`, same commit; the text is in `src/legacy/xbox/licenses/nxdk-hal-MIT.txt` | MIT |
| exception and context records in `system/seh/records.hpp` | nxdk `lib/xboxkrnl/xboxdef.h`, same commit | CC0-1.0 |
| `KProcess` in `bridge/processor.hpp`; the records of floating-point state, timers and statistics in `system/{ke,ps}` | nxdk `lib/xboxkrnl/xboxkrnl.h`, same commit | CC0-1.0 |
| the records of files, volumes, devices and their requests in `system/io/records.hpp` and `system/ob/ob.hpp` | nxdk `lib/xboxkrnl/xboxkrnl.h`, same commit | CC0-1.0 |
| the prototypes of `system/{rtl,xc}`, the date's fields, the generic mapping, the crypto vector and the sizes of its states | nxdk `lib/xboxkrnl/xboxkrnl.h`, same commit | CC0-1.0 |
| most numbers in `gfx/kelvin/methods.hpp`, under names of ours | [envytools](https://github.com/envytools/envytools) `f102b82381f3f11cee113d16374c87091db039d9`, `rnndb/graph/*.xml` | MIT |
| the program of the test `chip_bring_up`: `tests/legacy/xbox/gfx/pbkit_{interrupts,program,words}.hpp`, adapted: the same accesses and words in the same order. In tests only | nxdk `lib/pbkit/pbkit.c`, `112f0f4a52076a6db1f8f67c6ca7b118cc9341e9`; the text is in `src/legacy/xbox/licenses/nxdk-pbkit-MIT.txt` | MIT |
| what the vertex unit makes of zeros, infinities and values that are not numbers, the fog factors, the ends of w, in `gfx/vertex/{arithmetic,finish}.cpp` and as expected values in `tests/legacy/xbox/gfx/test_vertex_{exceptions,finish}.cpp`: readings from a console; no code | [nxdk_pgraph_tests](https://github.com/abaire/nxdk_pgraph_tests) `693d4b3ddeafb87df160f7f38e26fc635e71ffe7`, `src/tests/{vertex_shader_exceptional_value,fog_param,fog_exceptional_value,fog_eye_space_w,ff_w_exceptional,w_param}_tests*` (the first a table made from nxdk_low_level_nv2a_tests `c5e9319ae660e59b5e6144e1ef4adf593241db07`); the text is in `src/legacy/xbox/licenses/nxdk_pgraph_tests-MIT.txt` | MIT |
| what the texture stages and the register combiners do, in `gfx/fragment/{combiners,coordinates,finish,sampling,stage_programs,texel}.cpp` and as expected values in `tests/legacy/xbox/gfx/test_fragment_*.cpp`: readings from a console; no code | nxdk_pgraph_tests, same commit, `src/tests/{alpha_func,bump_env_lum,bump_map,color_key,combiner,dot_str3d_cube_q,dot_zw_gradient,pixel_shader,texture_2d_as_cubemap,texture_3d_as_2d,texture_border,texture_cubemap,texture_filter,texture_shadow_comparator,texture_signed_component}_tests*`, and its pictures ([nxdk_pgraph_tests_golden_results](https://github.com/abaire/nxdk_pgraph_tests_golden_results) `91ff0b66d25e571989e6ef43ada23cb128653aec`, looked at, not stored) | MIT; the pictures CC0-1.0 |
| how the texture formats widen and place their channels, the order of blocks in a compressed volume, border texels, anisotropy, clamps, and that YUV becomes RGB after the fog, in `gfx/texture/{convert,blocks,layout,sampler}.cpp` and as expected values in `tests/legacy/xbox/gfx/test_texture_*.cpp`: readings from a console; no code | nxdk_pgraph_tests, same commit, `src/tests/{color_space_convert,texture_format,texture_format_dxt,texture_border,texture_border_color,texture_anisotropy,texture_cubemap,texture_palette,volume_texture}_tests*`, and the same pictures, measured, not stored. The numbers of two formats that no test draws: xboxrecomp `src/d3d/d3d8_xbox.h`, `e71693bb389e604cefd2f39dc35cc18b1a8ff5c2` | MIT; the pictures CC0-1.0 |
| eighteen instructions of vertex programs as words, in `tests/legacy/xbox/gfx/test_vertex_decode.cpp`. In tests only | [nv2a_vsh_cpu](https://github.com/xemu-project/nv2a_vsh_cpu) `1115255708c10c4841b65dcd2223262e7a316598`, `test/disassembler` | Unlicense |
| the XBE format in `loader/{parse,tls,extras}.cpp` | [pyxbe](https://github.com/XboxDev/pyxbe) `d0351587aad929d6a1576b1c0094b362e95b1533` as the description | MIT |
| the disc's format in `loader/xdvdfs*.cpp` | [xdvdfs](https://github.com/antangelo/xdvdfs) `63296255a7f2f6766943ccbb0e4e948bdfde96ad`, `xdvdfs-core/src/layout`, as the description | MIT |

## To be brought or adapted by the packages

Each gets a row above when it is in the tree. The licence texts of the first and third are already in `src/legacy/xbox/licenses/`, because several packages adapt from them;
whoever joins the packages removes a text that nothing uses.

| Repository | Commit | Licence | For |
|---|---|---|---|
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) | `e71693bb389e604cefd2f39dc35cc18b1a8ff5c2` | MIT, except the files its `NOTICE` lists (LGPL-2.1-or-later, from xemu): those are not copied | USB controller and gamepad (`src/usb`), notes on what titles need |
| [nxdk](https://github.com/XboxDev/nxdk) | `112f0f4a52076a6db1f8f67c6ca7b118cc9341e9` | by file: `lib/hal`, `lib/pbkit/pbkit.c`, `lib/usb/libusbohci_xbox/xid_driver.*`, `lib/net/nvnetdrv/nvnetdrv.c` are MIT | how a program without the SDK drives each chip: what the tests do |
| [nxdk_pgraph_tests](https://github.com/abaire/nxdk_pgraph_tests) | `693d4b3ddeafb87df160f7f38e26fc635e71ffe7` | MIT | drawings of the 3D class as sequences of methods |

## Read, not copied

| Repository | Commit | Licence | For |
|---|---|---|---|
| Cxbx-Reloaded | `585c49a50af1255ab155099e06f24505f9c5a800` | GPL-2.0-or-later | the kernel's behaviour |
| nboxkrnl | `1dbd61a5f4f0d6688f6e81201e55ca431cdc9b7f` | GPL-2.0-or-later by file | the same, function by function |
| xbox_kernel_test_suite | `81d728603776b3564c1fa9b65ba55e5d6d7a5772` | GPL-3.0 | which answers of the kernel matter |
| xemu, `hw/xbox` | `ed6d2262827e7725e4471f71c29119361b3a96c4` | LGPL-2.0-or-later, GPL-2.0 for some files | registers and arithmetic of the chips |
| ShadowRecomp | `a71f13ca1c8e256b20eb2b88410995c1ca4a9131` | GPL-3.0 | what a finished port configures |

Numbers and behaviour are taken as facts, under names of ours. Nothing of these is in the tree.

## Licence doubts

| Component | Doubt |
|---|---|
| nxdk | no licence for the whole. `lib/pbkit/{nv_regs.h,nv_objects.h,outer.h,nv20_shader.h}` and `lib/net/nvnetdrv/nvnetdrv_regs.h` carry no licence line; the names of the last one are those of a GPL driver. Their numbers are used, not the files |
| xboxrecomp | two MIT files (`src/d3d/d3d8_swizzle.h`, `d3d8_combiners.h`) say "independently implemented" after xemu |
| `nv2a_combiner.{c,h}` of xboxrecomp, in tests | MIT by the repository, and not among the LGPL files of its `NOTICE`; but its header says that the encoding "follows xemu's pixel-shader generator" (`psh.c`, LGPL). No line of NUE's own combiners comes from it, and without the test nothing else needs it |
| nv2a_vsh_cpu | Unlicense for a disassembler that descends from Mesa code: Mesa's notice stays in the file |
| Numbers of the audio processor, and 60 of the 219 methods of the 3D class | only xemu has them. They are facts of the hardware, but the source is one LGPL project |

## Pending for the owner

| What | Why |
|---|---|
| [XbSymbolDatabase](https://github.com/Cxbx-Reloaded/XbSymbolDatabase): signatures of the SDK's functions by build | the data are ODbL-1.0, which is in neither list, and are fingerprints of SDK code. NUE's layer does not need them: it answers the console's hardware. A port that wants to replace an SDK function would |
| Golden pictures of [nxdk_pgraph_tests](https://github.com/abaire/nxdk_pgraph_tests_golden_results) | CC0-1.0, taken from a console. Not stored in NUE; a test may fetch them |

## Keys

NUE has no key of the console or of a title. The kernel's key exports are zeros, or what the host program supplies.
