// Arm ASR pass: new locks on thin features, clear of the reconstructed depth for the next frame (Arm's compute pass ffxm_fsr2_lock_pass.hlsl as a bgfx
// compute shader).
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. MIT licence: src/upscale/arm_asr/ffxm/LICENSE.txt.
#include "asr_pass.sh"

#define FSR2_BIND_SRV_LOCK_INPUT_LUMA                  0
#define FSR2_BIND_UAV_NEW_LOCKS                        1
#define FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH 2

#include "ffxm_fsr2_callbacks_bgfx.h"
#include "fsr2/ffxm_fsr2_common.h"
#include "fsr2/ffxm_fsr2_sample.h"
#include "fsr2/ffxm_fsr2_lock.h"

NUM_THREADS(8, 8, 1)
void main()
{
	uint2 uDispatchThreadId = gl_WorkGroupID.xy * uint2(8, 8) + gl_LocalInvocationID.xy;
	ComputeLock(FfxInt32x2(uDispatchThreadId));
}
