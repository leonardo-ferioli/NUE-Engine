// FSR 2 pass: new locks from the lock luma (AMD ffx_fsr2_lock_pass.hlsl as a bgfx compute shader).
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. MIT licence: src/upscale/fsr2/ffx/LICENSE.txt.
#include "fsr2_pass.sh"

#define FSR2_BIND_SRV_LOCK_INPUT_LUMA                  0
#define FSR2_BIND_UAV_NEW_LOCKS                        1
#define FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH 2

#include "ffx_fsr2_callbacks_bgfx.h"
#include "ffx_fsr2_common.h"
#include "ffx_fsr2_sample.h"
#include "ffx_fsr2_lock.h"

NUM_THREADS(8, 8, 1)
void main()
{
	uint2 uDispatchThreadId = gl_WorkGroupID.xy * uint2(8, 8) + gl_LocalInvocationID.xy;
	ComputeLock(uDispatchThreadId);
}
