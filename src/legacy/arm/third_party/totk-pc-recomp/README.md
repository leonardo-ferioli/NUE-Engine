# The header set for floating point and Advanced SIMD

`simd.h`, `simd_fp.h` and `fma.c` are `runtime/` of [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd03e489b5e09f150e7b684aa77ed0342a3e` (MIT), which has them from
[peiikai/LASRecomp](https://github.com/peiikai/LASRecomp) `da35b83` (MIT) and, `fma.c`, from musl (MIT). The licence with its three notices is `src/legacy/arm/licenses/totk-pc-recomp-MIT.txt`.

| File | State |
|---|---|
| `simd.h` | two changes, marked `NUE:`: `immintrin.h` is included only for x64; the slow paths have the calling convention `preserve_all` only on x64 outside Windows. On Windows C++ has no name for such a function, and on arm64 clang before 23 compiles a large one wrongly ([LLVM 204564](https://github.com/llvm/llvm-project/issues/204564)): `preserve_most` there |
| `simd_fp.h`, `fma.c` | as they are |
| `cpu.h`, `undef.h`, this page | NUE's own |

How it is used: `nue_legacy/arm/a64/float.h` includes `simd.h` into the namespace `nue::legacy::arm::a64_set`, with `RT_FPFORM` on x64 (shorter tests of a result, the processor's own conversion
towards zero: the same results). The functions take a `Cpu*`, which is `A64Context*`. Recompiled code calls none of it by name: it calls the thin functions of `float.h` and `simd.h` in
`include/nue_legacy/arm/a64/`, so that one group at a time can be replaced. `nue_legacy/arm/a64/simd.h` ends with `#include "totk-pc-recomp/undef.h"`.

`RT_FPNATIVE` (no look at the result) and `RT_VLOCALS` (vector registers in an array) are not used. `fma.c` defines `fma` and `fmaf` for x64 programs that are compiled without `-mfma`.
