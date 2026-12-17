// FSR 2 pass: reconstruct the previous frame's nearest depth, dilate depth and motion vectors, store the lock luma (AMD ffx_fsr2_reconstruct_previous_depth_pass.hlsl
// as a bgfx compute shader; the bgfx stages of SRVs and UAVs are distinct).
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. MIT licence: src/upscale/fsr2/ffx/LICENSE.txt.
#include "fsr2_pass.sh"

#define FSR2_BIND_SRV_INPUT_MOTION_VECTORS             0
#define FSR2_BIND_SRV_INPUT_DEPTH                      1
#define FSR2_BIND_SRV_INPUT_COLOR                      2
#define FSR2_BIND_SRV_INPUT_EXPOSURE                   3
#define FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH 4
#define FSR2_BIND_UAV_DILATED_MOTION_VECTORS           5
#define FSR2_BIND_UAV_DILATED_DEPTH                    6
#define FSR2_BIND_UAV_LOCK_INPUT_LUMA                  7

#include "ffx_fsr2_callbacks_bgfx.h"
#include "ffx_fsr2_common.h"
#include "ffx_fsr2_sample.h"
#include "ffx_fsr2_reconstruct_dilated_velocity_and_previous_depth.h"

NUM_THREADS(8, 8, 1)
void main()
{
	ReconstructAndDilate(FfxInt32x2(gl_GlobalInvocationID.xy));
}
