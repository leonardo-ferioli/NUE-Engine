// Arm ASR pass: luminance pyramid with the single pass downsampler (SPD): auto exposure and the shading-change mip (Arm's
// ffxm_fsr2_compute_luminance_pyramid_pass.hlsl as a bgfx compute shader, without quad operations).
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. MIT licence: src/upscale/arm_asr/ffxm/LICENSE.txt.
#include "asr_pass.sh"

#define FSR2_BIND_SRV_INPUT_COLOR              0
#define FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC        1
#define FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE 2
#define FSR2_BIND_UAV_EXPOSURE_MIP_5           3
#define FSR2_BIND_UAV_AUTO_EXPOSURE            4
#define FSR2_BIND_CB_SPD                       1

#include "ffxm_fsr2_callbacks_bgfx.h"
#include "fsr2/ffxm_fsr2_common.h"
#include "fsr2/ffxm_fsr2_compute_luminance_pyramid.h"

NUM_THREADS(256, 1, 1)
void main()
{
	ComputeAutoExposure(gl_WorkGroupID, gl_LocalInvocationIndex);
}
