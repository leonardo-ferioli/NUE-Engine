# Third-party notices of src/upscale

The built-in spatial upscalers port published MIT-licensed algorithms. The ported files repeat the notice of their source; this page collects them.
No vendor SDK, header or binary of NVIDIA or Intel is part of this directory (AMD's FSR 2 shader headers are, under their MIT licence): the DLSS and XeSS adapters (`vendor_runtime.cpp`) only look for the vendor's runtime on the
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
