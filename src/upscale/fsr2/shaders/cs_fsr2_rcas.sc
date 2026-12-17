// FSR 2 pass: RCAS sharpening of the accumulated colour into FSR 2's output (AMD ffx_fsr2_rcas_pass.hlsl, rewritten as a bgfx compute shader).
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. MIT licence: src/upscale/fsr2/ffx/LICENSE.txt.
#include "fsr2_pass.sh"

#define FSR2_BIND_SRV_INPUT_EXPOSURE  0
#define FSR2_BIND_SRV_RCAS_INPUT      1
#define FSR2_BIND_UAV_UPSCALED_OUTPUT 2

#include "ffx_fsr2_callbacks_bgfx.h"
#include "ffx_fsr2_common.h"

// cbRCAS: FsrRcasCon's con.x, the sharpness as a float (fsr2.cpp), read back as its bits like FidelityFX does.
uint4 RCASConfig() { return uint4(asuint(u_fsr2_pass[0].x), 0u, 0u, 0u); }

#include "ffx_fsr2_rcas.h"

NUM_THREADS(64, 1, 1)
void main()
{
	RCAS(gl_LocalInvocationID, gl_WorkGroupID, gl_GlobalInvocationID);
}
