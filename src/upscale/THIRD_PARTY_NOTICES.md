# Third-party notices of src/upscale

The built-in upscalers port published MIT- and BSD-3-Clause-licensed code. The ported files repeat the notice of their source; this page collects them.
No vendor SDK, header or binary of NVIDIA or Intel is part of this directory (AMD's FSR 2 and Arm's ASR shader headers are, under their MIT licences): the DLSS and XeSS adapters (`vendor_runtime.cpp`) only look for the vendor's runtime on the
user's machine and do not include or redistribute any of it (see README.md).

## AMD FidelityFX Super Resolution 1.0 (EASU, RCAS)

Used by: `shaders/fs_easu.sc`, `shaders/fs_rcas.sc`, `reference.h` (`easu*`, `rcas*`). Source: `ffx-fsr/ffx_fsr1.h` of
https://github.com/GPUOpen-Effects/FidelityFX-FSR (formulas ported to bgfx shader language and C++ in full precision; not the original file).

```
Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

## AMD FidelityFX Super Resolution 2.2.1 (FSR 2)

Used by: `fsr2/ffx/*.h` (AMD's shader headers, copied unchanged, each with its own notice; `fsr2/ffx/LICENSE.txt` is the repository's licence file),
`fsr2/ffx_fsr2_callbacks_bgfx.h` (AMD's `ffx_fsr2_callbacks_hlsl.h` rewritten for bgfx resources), `fsr2/shaders/cs_fsr2_*.sc` (AMD's `*_pass.hlsl` as bgfx compute
shaders). Source: https://github.com/GPUOpen-Effects/FidelityFX-FSR2 at commit 1680d1e ("FidelityFX FSR v2.2.1").

```
FidelityFX Super Resolution 2.2
=================================
Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

## Arm Accuracy Super Resolution 25.06 (Arm ASR)

Used by: `arm_asr/ffxm/*.h`, `arm_asr/ffxm/fsr2/*.h`, `arm_asr/ffxm/fsr1/ffxm_fsr1.h`, `arm_asr/ffxm/spd/ffxm_spd.h` (Arm's shader headers from `include/gpu`,
copied unchanged, each with its own notice), `arm_asr/ffxm/ffxm_fsr2_maximum_bias.h` (Arm's host table from `src/components/fsr2`, unchanged),
`arm_asr/ffxm/LICENSE.txt` (the repository's `LICENSES/MIT.txt`), `arm_asr/ffxm_fsr2_callbacks_bgfx.h` (Arm's `ffxm_fsr2_callbacks_hlsl.h` rewritten for bgfx
resources), `arm_asr/shaders/cs_asr_*.sc` (Arm's `src/backends/vk/shaders/fsr2/hlsl/*_pass*.hlsl` as bgfx compute shaders), `arm_asr/arm_asr.cpp` (host
constants and formulas of Arm's `src/components/fsr2/ffxm_fsr2.cpp`). Source: https://github.com/arm/accuracy-super-resolution-generic-library at commit
0501f490bd9946a2e1806b5363d7ab8a9a6a5e0a (release 25.06). Arm ASR is derived from AMD FidelityFX Super Resolution 2.2.2; both copyright lines are Arm's licence
text.

```
Copyright  © 2023 Advanced Micro Devices, Inc.
Copyright  © 2024-2025 Arm Limited.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## AMD FidelityFX Contrast Adaptive Sharpening (CAS)

Used by: `shaders/fs_cas.sc`, `reference.h` (`cas*`). Source: `ffx-cas/ffx_cas.h` of https://github.com/GPUOpen-Effects/FidelityFX-CAS (the no-scaling path,
ported). The header of `ffx_cas.h` says 2017-2019; the repository's LICENSE.txt says 2020. Both lines are kept.

```
Copyright (c) 2017-2019 Advanced Micro Devices, Inc. All rights reserved.
Copyright (c) 2020 Advanced Micro Devices, Inc. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

## Qualcomm Snapdragon Game Super Resolution 1 and 2 (SGSR 1, SGSR 2)

Used by: `shaders/fs_sgsr1.sc`, `reference.h` (`sgsr1*`) from `sgsr/v1/include/glsl/sgsr1_shader_mobile.frag` (Copyright (c) 2025, Qualcomm Innovation
Center, Inc.); `shaders/fs_sgsr2_convert.sc`, `shaders/fs_sgsr2_upscale.sc` from `sgsr/v2/include/glsl_2_pass_fs/sgsr2_convert.fs` and `sgsr2_upscale.fs`
(Copyright (c) 2024, Qualcomm Innovation Center, Inc.), and the host values of `sgsr2.cpp` from Qualcomm's sample `samples/sgsr2/code/main/sgsr2_context_frag.cpp`
of https://github.com/SnapdragonStudios/adreno-gpu-vulkan-code-sample-framework (BSD-3-Clause, the same terms). Source: https://github.com/SnapdragonGameStudios/snapdragon-gsr
at commit d926f074bcb9d714e179f1ce0fcb9ee2eeb5074e (ported to bgfx shader language and C++; not the original files). The repository's LICENSE:

```
Copyright (c) 2023, Qualcomm Innovation Center, Inc. All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.

SPDX-License-Identifier: BSD-3-Clause
```

Clause 2 applies to binaries: a game or SDK that ships libnue with these providers reproduces this notice in its documentation.

## Qualcomm Adreno Neural Fusion public headers (ANF)

Used by: `anf/public/anf.h`, `anf_sr.h`, `anf_fg.h`, `anf_types.h`, `anf_types_vk.h` (copied unchanged; `anf/public/LICENSE-BSD-3-Clause.txt` is the
repository's licence file for them) and `anf/anf.cpp` (which calls them). Source: https://github.com/SnapdragonGameStudios/adreno-neural-fusion at commit
2f29921da1453acd2fa428cfa05db15e9ef39a85. Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries, BSD-3-Clause (the full text is in
`anf/public/LICENSE-BSD-3-Clause.txt`). The ANF runtime `libanf.so` is NOT part of NUE: it is Qualcomm's binary under the "QTI No-Login Binary License"
(LICENSE.txt of that repository), which a game that ships it must follow.

## Intel XeSS public headers

Used by: `xess/inc/xess.h`, `xess/inc/xess_d3d12.h` (copied unchanged) and `xess/xess.cpp`. Source: https://github.com/intel/xess at commit
de0fb9c1c510661c571164e1418ceca8101dab69, `inc/` (Copyright (c) 2026 Intel Corporation, SPDX-License-Identifier: MIT; the full text is `xess/inc/MIT.txt`,
copied from `inc/MIT.txt`). The XeSS runtime (`libxess.dll`) is NOT part of NUE: it is under the Intel Simplified Software License (LICENSE.txt of that
repository), which a game that ships it must follow.

## Vendor binaries kept in the repository (src/upscale/runtimes; the user's decision, 2026-12-15)

**Flagged for the user (2026-12-26, NUE became AGPL-3.0-only or commercial, `LICENSING.md`).** The AGPL asks for the complete source of a
program that is given to others. A build that loads one of these runtimes, or DLSS or the FidelityFX SDK runtime, has a part with no source.
The copyright holder is not bound by this, and neither is a holder of the commercial licence; everyone else is. An additional permission
under section 7 of the AGPL for vendor upscaling runtimes settles it. **Decided by the user on 2026-12-26: the permission is in
`LICENSING.md`** ("Additional permission for vendor runtimes"). Each vendor's own terms still apply to its runtime.

Not open source and not under NUE's licence: unmodified vendor binaries, each under its own licence file next to it, which must accompany every copy.
* `runtimes/xess/win-x64/libxess.dll`: Intel XeSS SDK 3.0.2 runtime (https://github.com/intel/xess/releases/tag/v3.0.2). Licence: `runtimes/xess/LICENSE.txt`
  (Intel Simplified Software License, October 2022: use and redistribution in binary form only, without modification, reproducing Intel's copyright notice
  and these terms; no reverse engineering, decompilation, disassembly or modification "including during execution"; Intel's name not to be used to endorse
  derived products), plus `runtimes/xess/third-party-programs.txt`.
* `runtimes/anf/jniLibs/arm64-v8a/libanf.so`: Qualcomm Adreno Neural Fusion runtime (adreno-neural-fusion 2f29921). Licence: `runtimes/anf/LICENSE.txt`
  (QTI No-Login Binary License: redistribution in binary form only; it may only operate with platforms containing a Qualcomm chip; the licence file must be
  included; no reverse engineering; revocable; Qualcomm's names and marks not to be used).

## NVIDIA Image Scaling SDK v1.0.3 (NIS)

Used by: `shaders/fs_nis.sc`, `nis_coefficients.h` (the `coef_scale` / `coef_usm` tables of `NIS_Config.h`), `reference.h` (`nis*`). Source:
https://github.com/NVIDIAGameWorks/NVIDIAImageScaling (`NIS/NIS_Scaler.h` NVScaler path and `NIS/NIS_Config.h`; ported to a per-pixel fragment shader, SDR only).

```
The MIT License(MIT)

Copyright(c) 2022 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files(the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and / or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions :

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```
